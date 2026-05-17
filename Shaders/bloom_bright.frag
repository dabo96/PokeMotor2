#version 460 core
out vec4 FragColor;
in vec2 TexCoords;

uniform sampler2D hdrScene;
uniform float threshold;

void main() {
    vec3 color = texture(hdrScene, TexCoords).rgb;
    float brightness = dot(color, vec3(0.2126, 0.7152, 0.0722));
    // Soft knee: gradual transition instead of hard cutoff
    float soft = brightness - threshold + 0.5;
    soft = clamp(soft / 1.0, 0.0, 1.0);
    soft = soft * soft;
    float contribution = max(soft, step(threshold, brightness));
    FragColor = vec4(color * contribution, 1.0);
}
