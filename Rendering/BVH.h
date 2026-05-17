#pragma once
#include <glm/glm.hpp>
#include <vector>
#include <cstdint>

// Bounding Volume Hierarchy for triangle meshes. Used by SDFGenerator to
// accelerate closest-point and ray-vs-triangle queries from O(N) per voxel
// to O(log N + leaf_size). Layout is GPU-friendly: a flat array of 32-byte
// nodes plus the triangle list reordered so each leaf indexes a contiguous
// range. Right child is always at leftFirst + 1 (siblings allocated together).
namespace accel {

struct Triangle {
    glm::vec3 v0, v1, v2;
};

// 32 bytes. std430-compatible: vec3 + int packs into 16 bytes with natural
// alignment. Internal: triCount = 0, leftFirst = left child index (right = +1).
// Leaf:     triCount > 0, leftFirst = first triangle index in reordered list.
struct GPUNode {
    glm::vec3 aabbMin;
    int leftFirst;
    glm::vec3 aabbMax;
    int triCount;
};

class BVH {
public:
    // Build the BVH from the given triangles. Triangles are reordered in place
    // so each leaf's range is contiguous in the input array.
    void Build(std::vector<Triangle>& triangles, int leafSize = 4);

    const std::vector<GPUNode>& Nodes() const { return mNodes; }
    int NodeCount() const { return static_cast<int>(mNodes.size()); }

private:
    std::vector<GPUNode> mNodes;
    int mLeafSize = 4;

    // Fill the already-allocated slot at `nodeIdx` and recurse. Pre-allocates
    // both children adjacently so the rightChild = leftChild + 1 invariant
    // holds (GPU traversal exploits this — only leftFirst is stored).
    void Fill(std::vector<Triangle>& tris, int nodeIdx, int start, int end);
};

} // namespace accel
