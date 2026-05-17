#version 460 core
out vec4 FragColor;
in vec3 WorldPos;

uniform samplerCube environmentMap;
uniform vec3 skyTint;

void main() {
    vec3 envColor = texture(environmentMap, WorldPos).rgb;

    // Apply day/night sky tint
    envColor *= skyTint;

    // Tone mapping (to match composite shader)
    float a = 2.51;
    float b = 0.03;
    float c = 2.43;
    float d = 0.59;
    float e = 0.14;
    envColor = clamp((envColor * (a * envColor + b)) / (envColor * (c * envColor + d) + e), 0.0, 1.0);

    // Gamma correction
    envColor = pow(envColor, vec3(1.0 / 2.2));

    FragColor = vec4(envColor, 1.0);
}
