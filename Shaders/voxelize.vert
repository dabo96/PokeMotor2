#version 460 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoords;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vTexCoords;

uniform mat4 model;
uniform mat3 normalMatrix;

void main() {
    vec4 worldPos = model * vec4(aPos, 1.0);
    vWorldPos = worldPos.xyz;
    vNormal = normalize(normalMatrix * aNormal);
    vTexCoords = aTexCoords;
    gl_Position = worldPos; // geometry shader handles projection
}
