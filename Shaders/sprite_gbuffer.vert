#version 460 core
invariant gl_Position;

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoords;
layout (location = 3) in vec3 aTangent;
layout (location = 4) in vec3 aBitangent;

out vec3 FragPos;
out vec3 Normal;
out vec2 TexCoords;
out mat3 TBN;
out vec4 ClipPos;
out vec4 PrevClipPos;
flat out int InstanceID;

struct SpriteInstance {
    mat4 model;
    mat4 prevModel;
    vec4 color;
    vec4 uvOffsetScale;  // offset.xy, scale.xy
    vec4 material;       // alphaClip, metallic, roughness, flags
};

layout(std430, binding = 3) readonly buffer SpriteInstances {
    SpriteInstance instances[];
};

uniform mat4 view;
uniform mat4 projection;
uniform mat4 prevViewProjection;

void main() {
    SpriteInstance inst = instances[gl_InstanceID];
    InstanceID = gl_InstanceID;

    vec4 worldPos = inst.model * vec4(aPos, 1.0);
    FragPos = worldPos.xyz;

    mat3 normalMatrix = transpose(inverse(mat3(inst.model)));
    Normal = normalize(normalMatrix * aNormal);

    vec3 T = normalize(normalMatrix * aTangent);
    vec3 B = normalize(normalMatrix * aBitangent);
    TBN = mat3(T, B, Normal);

    // Decode flags: bit0=flipX, bit1=flipY
    int flags = int(inst.material.w);
    bool flipX = (flags & 1) != 0;
    bool flipY = (flags & 2) != 0;

    // Atlas UV with flip support
    vec2 uvOffset = inst.uvOffsetScale.xy;
    vec2 uvScale = inst.uvOffsetScale.zw;
    vec2 uv = vec2(aTexCoords.x, 1.0 - aTexCoords.y);

    if (flipX) uv.x = 1.0 - uv.x;
    if (flipY) uv.y = 1.0 - uv.y;

    TexCoords = uvOffset + uv * uvScale;

    ClipPos = projection * view * worldPos;
    PrevClipPos = prevViewProjection * inst.prevModel * vec4(aPos, 1.0);

    gl_Position = ClipPos;
}
