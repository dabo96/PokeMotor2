#version 460 core
invariant gl_Position;
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoords;
layout (location = 3) in vec3 aTangent;
layout (location = 4) in vec3 aBitangent;
layout (location = 5) in ivec4 aBoneIDs;
layout (location = 6) in vec4 aWeights;

out vec3 FragPos;
out vec3 Normal;
out vec2 TexCoords;
out mat3 TBN;
out vec4 ClipPos;
out vec4 PrevClipPos;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
uniform mat3 normalMatrix;

// TAA: previous frame matrices for motion vectors
uniform mat4 prevModel;
uniform mat4 prevViewProjection;

// Skeletal animation via SSBO (efficient single-transfer upload)
const int MAX_BONES = 128;
uniform bool hasAnimation;
layout(std430, binding = 0) buffer BoneMatrices {
    mat4 boneMatrices[MAX_BONES];
};

void main() {
    vec4 localPos = vec4(aPos, 1.0);
    vec3 localNormal = aNormal;
    vec3 localTangent = aTangent;
    vec3 localBitangent = aBitangent;

    // Apply skeletal animation if bones are present
    if (hasAnimation) {
        mat4 boneTransform = mat4(0.0);
        bool hasBone = false;
        for (int i = 0; i < 4; i++) {
            if (aBoneIDs[i] >= 0 && aBoneIDs[i] < MAX_BONES) {
                boneTransform += boneMatrices[aBoneIDs[i]] * aWeights[i];
                hasBone = true;
            }
        }

        if (hasBone) {
            localPos = boneTransform * vec4(aPos, 1.0);
            mat3 boneMat3 = mat3(boneTransform);
            localNormal = boneMat3 * aNormal;
            localTangent = boneMat3 * aTangent;
            localBitangent = boneMat3 * aBitangent;
        }
    }

    vec4 worldPos = model * localPos;
    FragPos = worldPos.xyz;
    Normal = normalMatrix * localNormal;
    TexCoords = aTexCoords;

    vec3 T = normalize(normalMatrix * localTangent);
    vec3 B = normalize(normalMatrix * localBitangent);
    vec3 N = normalize(Normal);
    TBN = mat3(T, B, N);

    gl_Position = projection * view * worldPos;

    // Motion vectors: current and previous clip-space positions
    ClipPos = gl_Position;
    vec4 prevWorldPos = prevModel * localPos;
    PrevClipPos = prevViewProjection * prevWorldPos;
}
