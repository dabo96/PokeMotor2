#version 460 core
out vec4 FragColor;
in vec2 TexCoords;

uniform sampler2D sceneTexture;   // HDR scene (already through TAA/DoF if enabled)
uniform sampler2D motionTexture;  // RG = per-pixel UV-space velocity from g-buffer
uniform float blurScale;          // tunable strength (1.0 = blur over full motion vector)
uniform int numSamples;           // typically 4-16

// Per-pixel deterministic hash for jitter (breaks the regular stride aliasing
// that fixed-stride sampling produces along the motion vector).
float Hash(vec2 uv) {
    return fract(sin(dot(uv, vec2(12.9898, 78.233))) * 43758.5453);
}

void main() {
    vec2 motion = texture(motionTexture, TexCoords).rg * blurScale;

    // Bail early for static pixels: avoid sampling overhead and the slight
    // chromatic smear that even a tiny stride can introduce.
    float motionLen = length(motion);
    if (motionLen < 1e-5) {
        FragColor = vec4(texture(sceneTexture, TexCoords).rgb, 1.0);
        return;
    }

    float jitter = Hash(TexCoords) - 0.5; // [-0.5, +0.5]

    vec3 color = vec3(0.0);
    float invN = 1.0 / float(numSamples);
    for (int i = 0; i < numSamples; ++i) {
        // Sample positions centred on the pixel and spread ± half the motion
        // vector, with per-pixel jitter to convert banding into noise that
        // TAA already integrated out (motion blur runs after TAA).
        float t = (float(i) + jitter) * invN - 0.5;
        vec2 sampleUV = TexCoords + motion * t;
        color += texture(sceneTexture, sampleUV).rgb;
    }
    FragColor = vec4(color * invN, 1.0);
}
