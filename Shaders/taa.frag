#version 460 core
out vec4 FragColor;
in vec2 TexCoords;

uniform sampler2D currentColor;   // current frame (after lighting, before post)
uniform sampler2D historyColor;   // previous frame TAA result
uniform sampler2D motionTexture;  // screen-space velocity (RG)

uniform vec2 texelSize;           // 1.0 / resolution
uniform bool historyValid;        // false on first frame or camera cut
uniform float sharpenStrength;    // CAS: 0.0=off, 0.5=moderate, 1.0=strong

// Tonemap/inverse for working in perceptual space (reduces firefly artifacts)
vec3 Tonemap(vec3 c) {
    return c / (1.0 + max(c.r, max(c.g, c.b)));
}

vec3 InverseTonemap(vec3 c) {
    return c / (1.0 - max(c.r, max(c.g, c.b)));
}

// YCoCg colour space: Y = luminance, Co/Cg = chroma. Variance-clipping in YCoCg
// avoids the chromatic fringe artifact that per-channel RGB clipping produces at
// silhouettes (each channel's AABB has a different shape → per-channel mismatch
// after clamp → visible RGB separation).
vec3 RGB2YCoCg(vec3 rgb) {
    return vec3(
        0.25 * rgb.r + 0.5 * rgb.g + 0.25 * rgb.b,
        0.5  * rgb.r              - 0.5  * rgb.b,
       -0.25 * rgb.r + 0.5 * rgb.g - 0.25 * rgb.b
    );
}

vec3 YCoCg2RGB(vec3 ycocg) {
    return vec3(
        ycocg.x + ycocg.y - ycocg.z,
        ycocg.x           + ycocg.z,
        ycocg.x - ycocg.y - ycocg.z
    );
}

void main() {
    // Sample current color
    vec3 current = texture(currentColor, TexCoords).rgb;

    if (!historyValid) {
        FragColor = vec4(current, 1.0);
        return;
    }

    // Read motion vector and compute reprojected UV
    vec2 motion = texture(motionTexture, TexCoords).rg;
    vec2 historyUV = TexCoords - motion;

    // If reprojected UV is outside screen, use current frame
    if (historyUV.x < 0.0 || historyUV.x > 1.0 || historyUV.y < 0.0 || historyUV.y > 1.0) {
        FragColor = vec4(current, 1.0);
        return;
    }

    // Sample history
    vec3 history = texture(historyColor, historyUV).rgb;

    // Variance clipping in YCoCg space (anti-fringe). We accumulate moments of the
    // 3x3 neighborhood in YCoCg, derive a tight bounding box `mean ± γ·σ`, and
    // clip the history into that box. YCoCg keeps chroma changes coupled across
    // RGB so silhouettes don't produce rainbow edges after clamping.
    vec3 moment1 = vec3(0.0);
    vec3 moment2 = vec3(0.0);

    for (int x = -1; x <= 1; x++) {
        for (int y = -1; y <= 1; y++) {
            vec2 offset = vec2(float(x), float(y)) * texelSize;
            vec3 c = RGB2YCoCg(Tonemap(texture(currentColor, TexCoords + offset).rgb));
            moment1 += c;
            moment2 += c * c;
        }
    }
    moment1 /= 9.0;
    moment2 /= 9.0;
    vec3 sigma = sqrt(max(moment2 - moment1 * moment1, vec3(0.0)));

    float gamma = 1.25;
    vec3 clampMin = moment1 - gamma * sigma;
    vec3 clampMax = moment1 + gamma * sigma;

    vec3 historyYCoCg = RGB2YCoCg(Tonemap(history));
    historyYCoCg = clamp(historyYCoCg, clampMin, clampMax);
    history = InverseTonemap(max(YCoCg2RGB(historyYCoCg), vec3(0.0)));

    // Blend: favor history for stable image, reduce with pixel velocity
    // Convert UV-space motion to pixel velocity (resolution-independent)
    float pixelVelocity = length(motion / texelSize);
    float blendFactor = mix(0.95, 0.7, clamp(pixelVelocity / 4.0, 0.0, 1.0));

    vec3 result = mix(current, history, blendFactor);

    // Contrast Adaptive Sharpening (AMD CAS, simplified)
    if (sharpenStrength > 0.0) {
        vec3 n = texture(currentColor, TexCoords + vec2(0.0, -texelSize.y)).rgb;
        vec3 s = texture(currentColor, TexCoords + vec2(0.0,  texelSize.y)).rgb;
        vec3 e = texture(currentColor, TexCoords + vec2( texelSize.x, 0.0)).rgb;
        vec3 w = texture(currentColor, TexCoords + vec2(-texelSize.x, 0.0)).rgb;

        vec3 minRGB = min(result, min(min(n, s), min(e, w)));
        vec3 maxRGB = max(result, max(max(n, s), max(e, w)));

        // CAS weight: less sharpening in high-contrast areas to avoid ringing
        vec3 rcpRange = 1.0 / (maxRGB - minRGB + vec3(0.001));
        vec3 amp = clamp(min(minRGB, 2.0 - maxRGB) * rcpRange, 0.0, 1.0);
        amp = sqrt(amp);

        float w1 = sharpenStrength * (amp.r + amp.g + amp.b) / 3.0;
        vec3 avg = (n + s + e + w) * 0.25;
        result = max(result + (result - avg) * w1, vec3(0.0));
    }

    FragColor = vec4(result, 1.0);
}
