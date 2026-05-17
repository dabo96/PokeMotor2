#version 460 core
out vec4 FragColor;
in vec2 TexCoords;

uniform sampler2D sceneTexture;
uniform sampler2D depthTexture;

uniform float focusDistance;
uniform float focusRange;
uniform float maxBlurRadius;
uniform float nearPlane;
uniform float farPlane;

// Linearize depth from [0,1] non-linear to view-space distance
float LinearizeDepth(float d) {
    float z = d * 2.0 - 1.0;
    return (2.0 * nearPlane * farPlane) / (farPlane + nearPlane - z * (farPlane - nearPlane));
}

// Calculate Circle of Confusion
float ComputeCoC(float depth) {
    float dist = abs(depth - focusDistance);
    float coc = clamp((dist - focusRange * 0.5) / (focusRange * 0.5 + 0.001), 0.0, 1.0);
    return coc;
}

void main() {
    vec2 texelSize = 1.0 / textureSize(sceneTexture, 0);
    float centerDepth = LinearizeDepth(texture(depthTexture, TexCoords).r);
    float centerCoC = ComputeCoC(centerDepth);

    if (centerCoC < 0.01) {
        FragColor = vec4(texture(sceneTexture, TexCoords).rgb, 1.0);
        return;
    }

    // Disc-based blur with Poisson-like sampling
    const int SAMPLES = 16;
    const vec2 poissonDisk[16] = vec2[](
        vec2(-0.94201624, -0.39906216),
        vec2( 0.94558609, -0.76890725),
        vec2(-0.09418410, -0.92938870),
        vec2( 0.34495938,  0.29387760),
        vec2(-0.91588581,  0.45771432),
        vec2(-0.81544232, -0.87912464),
        vec2(-0.38277543,  0.27676845),
        vec2( 0.97484398,  0.75648379),
        vec2( 0.44323325, -0.97511554),
        vec2( 0.53742981, -0.47373420),
        vec2(-0.26496911, -0.41893023),
        vec2( 0.79197514,  0.19090188),
        vec2(-0.24188840,  0.99706507),
        vec2(-0.81409955,  0.91437590),
        vec2( 0.19984126,  0.78641367),
        vec2( 0.14383161, -0.14100790)
    );

    float blurRadius = centerCoC * maxBlurRadius;
    vec3 color = vec3(0.0);
    float totalWeight = 0.0;

    for (int i = 0; i < SAMPLES; i++) {
        vec2 offset = poissonDisk[i] * blurRadius * texelSize;
        vec2 sampleUV = TexCoords + offset;

        float sampleDepth = LinearizeDepth(texture(depthTexture, sampleUV).r);
        float sampleCoC = ComputeCoC(sampleDepth);

        // Prevent sharp foreground objects from bleeding into background blur
        float weight = (sampleDepth >= centerDepth) ? 1.0 : sampleCoC;

        color += texture(sceneTexture, sampleUV).rgb * weight;
        totalWeight += weight;
    }

    color /= max(totalWeight, 0.001);

    // Blend with original based on CoC for smooth transition
    vec3 original = texture(sceneTexture, TexCoords).rgb;
    FragColor = vec4(mix(original, color, centerCoC), 1.0);
}
