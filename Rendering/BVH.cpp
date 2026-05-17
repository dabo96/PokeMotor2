#include "BVH.h"
#include <algorithm>
#include <limits>

namespace accel {

void BVH::Build(std::vector<Triangle>& triangles, int leafSize) {
    mLeafSize = std::max(1, leafSize);
    mNodes.clear();
    if (triangles.empty()) return;

    mNodes.reserve(2 * triangles.size());
    mNodes.push_back({}); // root at index 0
    Fill(triangles, 0, 0, static_cast<int>(triangles.size()));
}

void BVH::Fill(std::vector<Triangle>& tris, int nodeIdx, int start, int end) {
    glm::vec3 minP(std::numeric_limits<float>::max());
    glm::vec3 maxP(std::numeric_limits<float>::lowest());
    for (int i = start; i < end; ++i) {
        const auto& t = tris[i];
        minP = glm::min(minP, glm::min(t.v0, glm::min(t.v1, t.v2)));
        maxP = glm::max(maxP, glm::max(t.v0, glm::max(t.v1, t.v2)));
    }
    mNodes[nodeIdx].aabbMin = minP;
    mNodes[nodeIdx].aabbMax = maxP;

    int count = end - start;
    if (count <= mLeafSize) {
        mNodes[nodeIdx].leftFirst = start;
        mNodes[nodeIdx].triCount = count;
        return;
    }

    // Split along longest axis at the centroid median.
    glm::vec3 extent = maxP - minP;
    int axis = 0;
    if (extent.y > extent[axis]) axis = 1;
    if (extent.z > extent[axis]) axis = 2;

    int mid = start + count / 2;
    std::nth_element(
        tris.begin() + start, tris.begin() + mid, tris.begin() + end,
        [axis](const Triangle& a, const Triangle& b) {
            float ca = (a.v0[axis] + a.v1[axis] + a.v2[axis]) * (1.0f / 3.0f);
            float cb = (b.v0[axis] + b.v1[axis] + b.v2[axis]) * (1.0f / 3.0f);
            return ca < cb;
        });

    int leftChild = static_cast<int>(mNodes.size());
    mNodes.push_back({});
    mNodes.push_back({});

    Fill(tris, leftChild,     start, mid);
    Fill(tris, leftChild + 1, mid,   end);

    mNodes[nodeIdx].leftFirst = leftChild;
    mNodes[nodeIdx].triCount = 0;
}

} // namespace accel
