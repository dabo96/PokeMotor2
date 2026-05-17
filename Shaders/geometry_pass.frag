#version 460 core
layout (location = 0) out vec4 gPosition;  // RGB: position, A: metallic
layout (location = 1) out vec4 gNormal;    // RGB: normal, A: roughness
layout (location = 2) out vec4 gAlbedo;    // RGB: albedo, A: AO
layout (location = 3) out vec4 gEmissive;  // RGB: emissive color (HDR)
layout (location = 4) out vec2 gMotion;    // RG: screen-space velocity

in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoords;
in mat3 TBN;
in vec4 ClipPos;
in vec4 PrevClipPos;

// Fixed texture units: 0=diffuse, 1=normal, 2=metallic, 3=roughness, 4=ao, 5=metallicRoughness(combined)
uniform sampler2D texture_diffuse1;
uniform sampler2D texture_normal1;
uniform sampler2D texture_metallic1;
uniform sampler2D texture_roughness1;
uniform sampler2D texture_ao1;
uniform sampler2D texture_metallic_roughness1;

// Flags indicating which textures the mesh actually has
uniform bool hasDiffuseMap;
uniform bool hasNormalMap;
uniform bool hasMetallicMap;
uniform bool hasRoughnessMap;
uniform bool hasAOMap;
uniform bool hasMetallicRoughnessMap;

// Emissive (set per-entity from CPU)
uniform vec3 emissiveColor;

// Subsurface scattering
uniform float sssStrength;
uniform vec3 sssTintColor;

// Dissolve effect
uniform bool dissolveEnabled;
uniform float dissolveAmount;
uniform vec3 dissolveEdgeColor;
uniform float dissolveEdgeWidth;
uniform float dissolveNoiseScale;
uniform sampler2D dissolveNoise; // unit 6

void main() {
    // Dissolve: discard fragments based on noise threshold
    if (dissolveEnabled) {
        float noise = texture(dissolveNoise, TexCoords * dissolveNoiseScale).r;
        if (noise < dissolveAmount)
            discard;
    }

    // Position + metallic
    gPosition.rgb = FragPos;

    float metallic = 0.0;
    float roughness = 0.5;
    float ao = 1.0;

    if (hasMetallicRoughnessMap) {
        // glTF combined texture: R=AO, G=Roughness, B=Metallic
        vec3 arm = texture(texture_metallic_roughness1, TexCoords).rgb;
        ao = arm.r;
        roughness = arm.g;
        metallic = arm.b;
    } else {
        metallic = hasMetallicMap ? texture(texture_metallic1, TexCoords).r : 0.0;
        roughness = hasRoughnessMap ? texture(texture_roughness1, TexCoords).r : 0.5;
        ao = hasAOMap ? texture(texture_ao1, TexCoords).r : 1.0;
    }

    gPosition.a = metallic;

    // Normal
    vec3 normal = normalize(Normal);
    if (hasNormalMap) {
        vec3 tangentNormal = texture(texture_normal1, TexCoords).rgb * 2.0 - 1.0;
        normal = normalize(TBN * tangentNormal);
    }

    // Geometric specular anti-aliasing: increase roughness where normals
    // change rapidly across the screen to prevent specular noise/banding
    vec3 dNdx = dFdx(normal);
    vec3 dNdy = dFdy(normal);
    float normalVariance = max(dot(dNdx, dNdx), dot(dNdy, dNdy));
    float kernelRoughness = min(2.0 * normalVariance, 0.18);
    roughness = sqrt(roughness * roughness + kernelRoughness);
    roughness = max(roughness, 0.045);

    gNormal.rgb = normal;

    // Roughness
    gNormal.a = roughness;

    // Albedo
    vec3 albedo = hasDiffuseMap ? texture(texture_diffuse1, TexCoords).rgb : vec3(0.8);
    float alpha = hasDiffuseMap ? texture(texture_diffuse1, TexCoords).a : 1.0;
    if (alpha < 0.1)
        discard;
    gAlbedo.rgb = albedo;

    // AO
    gAlbedo.a = ao;

    // Emissive (base + dissolve edge glow)
    vec3 finalEmissive = emissiveColor;
    if (dissolveEnabled) {
        float noise = texture(dissolveNoise, TexCoords * dissolveNoiseScale).r;
        float edge = smoothstep(dissolveAmount, dissolveAmount + dissolveEdgeWidth, noise);
        float edgeGlow = 1.0 - edge;
        finalEmissive += dissolveEdgeColor * edgeGlow * 5.0;
    }
    // Pack SSS strength in emissive alpha channel
    gEmissive = vec4(finalEmissive, sssStrength);

    // Motion vectors: difference in NDC between current and previous frame
    vec2 curNDC = (ClipPos.xy / ClipPos.w) * 0.5 + 0.5;
    vec2 prevNDC = (PrevClipPos.xy / PrevClipPos.w) * 0.5 + 0.5;
    gMotion = curNDC - prevNDC;
}
