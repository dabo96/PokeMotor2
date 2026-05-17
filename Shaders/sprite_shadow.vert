#version 460 core

layout (location = 0) in vec3 aPos;
layout (location = 2) in vec2 aTexCoords;

out vec2 TexCoords;
flat out int InstanceID;

// Per-instance data from SSBO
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

uniform mat4 lightSpaceMatrix;

void main() {
    SpriteInstance inst = instances[gl_InstanceID];
    InstanceID = gl_InstanceID;

    int flags = int(inst.material.w);
    bool flipX = (flags & 1) != 0;
    bool flipY = (flags & 2) != 0;

    vec2 uvOffset = inst.uvOffsetScale.xy;
    vec2 uvScale = inst.uvOffsetScale.zw;
    vec2 uv = vec2(aTexCoords.x, 1.0 - aTexCoords.y);
    if (flipX) uv.x = 1.0 - uv.x;
    if (flipY) uv.y = 1.0 - uv.y;
    TexCoords = uvOffset + uv * uvScale;

    gl_Position = lightSpaceMatrix * inst.model * vec4(aPos, 1.0);
}
