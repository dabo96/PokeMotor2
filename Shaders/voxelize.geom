#version 460 core
layout (triangles) in;
layout (triangle_strip, max_vertices = 3) out;

in vec3 vWorldPos[];
in vec3 vNormal[];
in vec2 vTexCoords[];

out vec3 gWorldPos;
out vec3 gNormal;
out vec2 gTexCoords;

uniform vec3 uVoxelGridMin;
uniform vec3 uVoxelGridMax;

void main() {
    // Find dominant axis for this triangle (project onto the axis with largest face area)
    vec3 faceNormal = abs(cross(vWorldPos[1] - vWorldPos[0], vWorldPos[2] - vWorldPos[0]));

    // Determine which axis has the largest projection
    int dominantAxis = 0;
    if (faceNormal.y > faceNormal.x && faceNormal.y > faceNormal.z) dominantAxis = 1;
    else if (faceNormal.z > faceNormal.x && faceNormal.z > faceNormal.y) dominantAxis = 2;

    vec3 gridSize = uVoxelGridMax - uVoxelGridMin;

    for (int i = 0; i < 3; i++) {
        gWorldPos = vWorldPos[i];
        gNormal = vNormal[i];
        gTexCoords = vTexCoords[i];

        // Normalize to [0, 1] within voxel grid
        vec3 ndc = (vWorldPos[i] - uVoxelGridMin) / gridSize;

        // Project onto dominant axis → map to [-1, 1] clip space
        vec2 projected;
        if (dominantAxis == 0)      projected = ndc.yz; // X dominant → project onto YZ
        else if (dominantAxis == 1) projected = ndc.xz; // Y dominant → project onto XZ
        else                        projected = ndc.xy; // Z dominant → project onto XY

        gl_Position = vec4(projected * 2.0 - 1.0, 0.0, 1.0);
        EmitVertex();
    }
    EndPrimitive();
}
