#version 460 core

layout (location = 0) out vec4 gPosition;   // RGB: position, A: metallic
layout (location = 1) out vec4 gNormal;     // RGB: normal, A: roughness
layout (location = 2) out vec4 gAlbedo;     // RGB: albedo, A: AO
layout (location = 3) out vec4 gEmissive;   // RGB: emissive, A: unlit marker (1.0 = skip lighting)
layout (location = 4) out vec2 gMotion;     // RG: screen-space velocity

in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoords;
in mat3 TBN;
in vec4 ClipPos;
in vec4 PrevClipPos;
flat in int InstanceID;

struct SpriteInstance {
    mat4 model;
    mat4 prevModel;
    vec4 color;
    vec4 uvOffsetScale;
    vec4 material;       // alphaClip, metallic, roughness, flags
};

layout(std430, binding = 3) readonly buffer SpriteInstances {
    SpriteInstance instances[];
};

uniform sampler2D texture_diffuse1;

void main() {
    SpriteInstance inst = instances[InstanceID];

    vec4 texColor = texture(texture_diffuse1, TexCoords);
    float alpha = texColor.a * inst.color.a;

    if (alpha < inst.material.x) discard;

    vec3 albedo = texColor.rgb * inst.color.rgb;
    vec3 N = normalize(Normal);

    // Decode flags: bit2=unlit
    int flags = int(inst.material.w);
    bool unlit = (flags & 4) != 0;

    gPosition = vec4(FragPos, inst.material.y);   // metallic
    gNormal   = vec4(N, inst.material.z);          // roughness
    gAlbedo   = vec4(albedo, 1.0);

    // Unlit sprites: write albedo as emissive, mark gEmissive.a = 1.0
    // The lighting pass will detect this and output emissive directly
    if (unlit) {
        gEmissive = vec4(albedo, 1.0);
    } else {
        gEmissive = vec4(0.0, 0.0, 0.0, 0.0);
    }

    vec2 currNDC = (ClipPos.xy / ClipPos.w) * 0.5 + 0.5;
    vec2 prevNDC = (PrevClipPos.xy / PrevClipPos.w) * 0.5 + 0.5;
    gMotion = currNDC - prevNDC;
}
