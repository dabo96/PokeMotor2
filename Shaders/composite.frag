#version 460 core
out vec4 FragColor;
in vec2 TexCoords;

uniform sampler2D sceneTexture;
uniform sampler2D volumetricTexture;
uniform sampler2D gNormal;
uniform sampler2D depthTexture;
uniform sampler2D bloomTexture;
uniform sampler2D gEmissive;
uniform bool volumetricEnabled;
uniform bool bloomEnabled;
uniform float outlineThickness;
uniform vec2 texelSize;
uniform float exposure;

// Fade transition
uniform float fadeOpacity;
uniform vec3  fadeColor;

// Color Grading
uniform bool colorGradingEnabled;
uniform float cgTemperature;   // -1.0 cool .. +1.0 warm
uniform float cgTint;          // -1.0 green .. +1.0 magenta
uniform float cgSaturation;    // 0.0 grayscale .. 1.0 normal .. 2.0 vivid
uniform float cgContrast;      // 0.0 flat .. 1.0 normal .. 2.0 high
uniform float cgBrightness;    // -1.0 dark .. 0.0 normal .. +1.0 bright
uniform vec3  cgLiftShadows;   // additive color shift in shadows
uniform vec3  cgGammaMiddle;   // multiplicative color shift in midtones
uniform vec3  cgGainHighlights;// multiplicative color shift in highlights

// ---------- Color Grading ----------

vec3 ApplyTemperatureTint(vec3 color, float temp, float tint) {
    // Temperature: shift blue-orange axis
    color.r += temp * 0.1;
    color.b -= temp * 0.1;
    // Tint: shift green-magenta axis
    color.g += tint * 0.05;
    return max(color, 0.0);
}

vec3 ApplyLiftGammaGain(vec3 color, vec3 lift, vec3 gamma, vec3 gain) {
    // Lift: affects shadows (adds color to dark areas)
    color = color + lift * (1.0 - color);
    // Gamma: affects midtones (power curve)
    vec3 g = max(1.0 / (gamma + 0.001), vec3(0.001));
    color = pow(max(color, vec3(0.0)), g);
    // Gain: affects highlights (multiplies bright areas)
    color *= gain;
    return color;
}

vec3 ApplyColorGrading(vec3 color) {
    // Brightness
    color += vec3(cgBrightness * 0.2);
    color = max(color, 0.0);

    // Temperature & Tint
    color = ApplyTemperatureTint(color, cgTemperature, cgTint);

    // Contrast (pivot at 0.5 in tonemapped space)
    color = (color - 0.5) * cgContrast + 0.5;
    color = max(color, 0.0);

    // Saturation
    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(vec3(luma), color, cgSaturation);
    color = max(color, 0.0);

    // Lift / Gamma / Gain (color wheels)
    color = ApplyLiftGammaGain(color, cgLiftShadows, cgGammaMiddle, cgGainHighlights);

    return clamp(color, 0.0, 1.0);
}

// ---------- Bilateral Upsampling for half-res volumetric fog ----------

vec4 BilateralUpsampleFog(vec2 uv) {
    // Depth-aware upsampling: weight 4 bilinear neighbors by depth similarity
    // to prevent fog bleeding across depth discontinuities (object edges)
    float centerDepth = texture(depthTexture, uv).r;

    vec2 halfTexelSize = texelSize * 2.0; // volumetric is half-res
    vec2 offsets[4] = vec2[](
        vec2(-0.5, -0.5) * halfTexelSize,
        vec2( 0.5, -0.5) * halfTexelSize,
        vec2(-0.5,  0.5) * halfTexelSize,
        vec2( 0.5,  0.5) * halfTexelSize
    );

    float depthSigma = 0.005; // sensitivity to depth differences
    vec4 totalFog = vec4(0.0);
    float totalWeight = 0.0;

    for (int i = 0; i < 4; i++) {
        vec2 sampleUV = uv + offsets[i];
        float sampleDepth = texture(depthTexture, sampleUV).r;
        float depthDiff = abs(centerDepth - sampleDepth);
        float weight = exp(-depthDiff * depthDiff / (2.0 * depthSigma * depthSigma));

        totalFog += texture(volumetricTexture, sampleUV) * weight;
        totalWeight += weight;
    }

    return totalFog / max(totalWeight, 0.001);
}

// ---------- Sobel Edge Detection ----------

float SobelEdge() {
    // Sample normals in a 3x3 grid
    float sobelX[9] = float[](
        -1.0, 0.0, 1.0,
        -2.0, 0.0, 2.0,
        -1.0, 0.0, 1.0
    );
    float sobelY[9] = float[](
        -1.0, -2.0, -1.0,
         0.0,  0.0,  0.0,
         1.0,  2.0,  1.0
    );

    vec2 offsets[9] = vec2[](
        vec2(-1, -1), vec2(0, -1), vec2(1, -1),
        vec2(-1,  0), vec2(0,  0), vec2(1,  0),
        vec2(-1,  1), vec2(0,  1), vec2(1,  1)
    );

    // Edge detection on normals
    float edgeNormalX = 0.0, edgeNormalY = 0.0;
    // Edge detection on depth
    float edgeDepthX = 0.0, edgeDepthY = 0.0;

    for (int i = 0; i < 9; i++) {
        vec2 uv = TexCoords + offsets[i] * texelSize * outlineThickness;
        vec3 normalSample = texture(gNormal, uv).rgb;
        float depthSample = texture(depthTexture, uv).r;

        float normalLum = dot(normalSample, vec3(0.333));
        edgeNormalX += normalLum * sobelX[i];
        edgeNormalY += normalLum * sobelY[i];

        edgeDepthX += depthSample * sobelX[i];
        edgeDepthY += depthSample * sobelY[i];
    }

    float edgeNormal = sqrt(edgeNormalX * edgeNormalX + edgeNormalY * edgeNormalY);
    float edgeDepth = sqrt(edgeDepthX * edgeDepthX + edgeDepthY * edgeDepthY);

    // Combine edges (normals catch surface discontinuities, depth catches silhouettes)
    float edge = max(
        smoothstep(0.2, 0.6, edgeNormal),
        smoothstep(0.001, 0.01, edgeDepth)
    );

    return edge;
}

void main() {
    vec3 sceneColor = texture(sceneTexture, TexCoords).rgb;

    // Apply volumetric fog (bilateral upsampled from half-res to avoid edge bleeding)
    // Correct volumetric equation: L_out = L_in * transmittance + L_inscattered
    // fog.a = absorption (fogFactor), fog.rgb = accumulated inscattered light
    if (volumetricEnabled) {
        vec4 fog = BilateralUpsampleFog(TexCoords);
        sceneColor = sceneColor * (1.0 - fog.a) + fog.rgb;
    }

    // Apply bloom (additive blend before tone mapping)
    if (bloomEnabled) {
        vec3 bloom = texture(bloomTexture, TexCoords).rgb;
        sceneColor += bloom;
    }

    // Sobel edge detection for cel-shading outlines (skip unlit sprites)
    if (outlineThickness > 0.0) {
        float unlitMarker = texture(gEmissive, TexCoords).a;
        if (unlitMarker < 0.5) {
            float edge = SobelEdge();
            vec3 outlineColor = vec3(0.08, 0.05, 0.05);
            sceneColor = mix(sceneColor, outlineColor, edge * 0.85);
        }
    }

    // Exposure adjustment
    sceneColor *= exposure;

    // Tone mapping (ACES Filmic)
    vec3 x = sceneColor;
    float a = 2.51;
    float b = 0.03;
    float c = 2.43;
    float d = 0.59;
    float e = 0.14;
    sceneColor = clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);

    // Color grading (applied in tonemapped [0,1] space, before gamma)
    if (colorGradingEnabled) {
        sceneColor = ApplyColorGrading(sceneColor);
    }

    // Gamma correction
    sceneColor = pow(sceneColor, vec3(1.0 / 2.2));

    // Fade transition overlay
    sceneColor = mix(sceneColor, fadeColor, fadeOpacity);

    FragColor = vec4(sceneColor, 1.0);
}
