#version 460 core
invariant gl_Position;
layout (location = 0) in vec3 aPos;
layout (location = 5) in ivec4 aBoneIDs;
layout (location = 6) in vec4 aWeights;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
uniform bool hasAnimation;

const int MAX_BONES = 128;
layout(std430, binding = 0) buffer BoneMatrices {
    mat4 boneMatrices[MAX_BONES];
};

void main() {
    vec4 localPos = vec4(aPos, 1.0);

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
        }
    }

    // Must match geometry_pass.vert EXACTLY to avoid depth precision mismatch with GL_LEQUAL
    vec4 worldPos = model * localPos;
    gl_Position = projection * view * worldPos;
}
