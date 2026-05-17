#version 460 core

in vec3 gWorldPos;
in vec3 gNormal;
in vec2 gTexCoords;

// Atomic accumulation textures (R32UI) for race-free voxelization.
// Albedo: TRUE averaging via 2 packed R32UI textures.
//   uAccumAlbedoRG packs (R_sum<<16) | G_sum — each channel has 16 bits,
//   supports up to 256 fragments × 255 = 65280 before overflow.
//   uAccumAlbedoBC packs (B_sum<<16) | count.
//   imageAtomicAdd on each gives a race-free sum; resolve.comp divides by count.
// Normal & Emissive: imageAtomicMax (bias OK — normals are similar within a voxel,
// emissive is typically binary).
layout(r32ui, binding = 0) uniform uimage3D uAccumAlbedoRG;
layout(r32ui, binding = 1) uniform uimage3D uAccumAlbedoBC;
layout(r32ui, binding = 2) uniform uimage3D uAccumNormal;
layout(r32ui, binding = 3) uniform uimage3D uAccumEmissive;

uniform vec3 uVoxelGridMin;
uniform vec3 uVoxelGridMax;
uniform int uVoxelResolution;

uniform sampler2D texture_diffuse1;

// Per-entity emissive color (set by renderer for emissive entities)
uniform vec3 uEmissiveColor;

// Alpha clip threshold (0.0 = no clip for meshes, >0 for sprites)
uniform float uAlphaClip;

// Pack RGB into a uint for the max-based accumulators (normal, emissive):
// Count(8) | B(8) | G(8) | R(8). Count bit is set so resolve can detect empty voxels.
uint PackColor(vec3 color) {
    uvec3 c = uvec3(clamp(color, 0.0, 1.0) * 255.0 + 0.5);
    return c.r | (c.g << 8u) | (c.b << 16u) | (1u << 24u);
}

void main() {
    // Compute voxel coordinate
    vec3 ndc = (gWorldPos - uVoxelGridMin) / (uVoxelGridMax - uVoxelGridMin);

    // Discard fragments outside the grid
    if (any(lessThan(ndc, vec3(0.0))) || any(greaterThanEqual(ndc, vec3(1.0)))) {
        discard;
    }

    ivec3 voxelCoord = ivec3(ndc * float(uVoxelResolution));
    voxelCoord = clamp(voxelCoord, ivec3(0), ivec3(uVoxelResolution - 1));

    // Sample albedo from diffuse texture
    vec4 texSample = texture(texture_diffuse1, gTexCoords);
    if (texSample.a < uAlphaClip) discard;
    vec3 albedo = texSample.rgb;

    // Encode normal
    vec3 N = normalize(gNormal);
    vec3 normalEnc = N * 0.5 + 0.5;

    // Albedo: true running average via imageAtomicAdd.
    // Each component contributes 0-255 to its 16-bit slot in the packed uint.
    uvec3 a = uvec3(clamp(albedo, 0.0, 1.0) * 255.0 + 0.5);
    imageAtomicAdd(uAccumAlbedoRG, voxelCoord, (a.r << 16u) | a.g);
    imageAtomicAdd(uAccumAlbedoBC, voxelCoord, (a.b << 16u) | 1u);

    // Normal: atomicMax (acceptable bias — normals within a voxel cluster tightly).
    imageAtomicMax(uAccumNormal, voxelCoord, PackColor(normalEnc));

    // Emissive: accumulate if the entity has emissive color
    if (any(greaterThan(uEmissiveColor, vec3(0.001)))) {
        vec3 emissiveClamped = clamp(uEmissiveColor, 0.0, 1.0);
        imageAtomicMax(uAccumEmissive, voxelCoord, PackColor(emissiveClamped));
    }
}
