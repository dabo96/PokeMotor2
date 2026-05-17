#version 460 core

in vec2 TexCoords;
flat in int InstanceID;

struct SpriteInstance {
    mat4 model;
    mat4 prevModel;
    vec4 color;
    vec4 uvOffsetScale;
    vec4 material;
};

layout(std430, binding = 3) readonly buffer SpriteInstances {
    SpriteInstance instances[];
};

uniform sampler2D texture_diffuse1;

void main() {
    float alpha = texture(texture_diffuse1, TexCoords).a;
    if (alpha < instances[InstanceID].material.x) discard;
    // Depth written automatically by GL
}
