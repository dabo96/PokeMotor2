#include "SDFGenerator.h"
#include "Shader.h"
#include "Model.h"
#include "BVH.h"
#include <iostream>
#include <vector>
#include <chrono>

void SDFGenerator::Init() {
    mComputeShader = new Shader("Shaders/sdf_generate.comp");
    std::cout << "SDFGenerator: Initialized." << std::endl;
}

SDFGenerator::SDFData SDFGenerator::Generate(const Model& model, int resolution, float padding) {
    // Extract triangles into the BVH-friendly Triangle layout. The BVH reorders
    // this array in place so leaf nodes index contiguous ranges.
    std::vector<accel::Triangle> triangles;
    glm::vec3 aabbMin(1e20f);
    glm::vec3 aabbMax(-1e20f);

    for (const auto& mesh : model.meshes) {
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            accel::Triangle t;
            t.v0 = mesh.vertices[mesh.indices[i + 0]].Position;
            t.v1 = mesh.vertices[mesh.indices[i + 1]].Position;
            t.v2 = mesh.vertices[mesh.indices[i + 2]].Position;
            triangles.push_back(t);

            aabbMin = glm::min(aabbMin, glm::min(t.v0, glm::min(t.v1, t.v2)));
            aabbMax = glm::max(aabbMax, glm::max(t.v0, glm::max(t.v1, t.v2)));
        }
    }

    if (triangles.empty()) {
        std::cerr << "SDFGenerator: No triangles found in model." << std::endl;
        return {};
    }

    glm::vec3 extent = aabbMax - aabbMin;
    glm::vec3 pad = extent * padding;
    aabbMin -= pad;
    aabbMax += pad;

    int triangleCount = static_cast<int>(triangles.size());

    // Build BVH (reorders triangles in place). The shader traverses this tree
    // for both closest-point and sign-vote ray queries, replacing the O(N)
    // loop with O(log N + leaf_size).
    auto bvhStart = std::chrono::steady_clock::now();
    accel::BVH bvh;
    bvh.Build(triangles, /*leafSize=*/ 4);
    auto bvhEnd = std::chrono::steady_clock::now();
    double bvhMs = std::chrono::duration<double, std::milli>(bvhEnd - bvhStart).count();

    std::cout << "SDFGenerator: Generating " << resolution << "^3 SDF from "
              << triangleCount << " triangles. BVH "
              << bvh.NodeCount() << " nodes built in " << bvhMs << " ms..." << std::endl;

    // Pack triangles for GPU (vec4 padded for std430 alignment).
    struct GPUTriangle { glm::vec4 v0, v1, v2; };
    std::vector<GPUTriangle> triangleData(triangles.size());
    for (size_t i = 0; i < triangles.size(); ++i) {
        triangleData[i].v0 = glm::vec4(triangles[i].v0, 0.0f);
        triangleData[i].v1 = glm::vec4(triangles[i].v1, 0.0f);
        triangleData[i].v2 = glm::vec4(triangles[i].v2, 0.0f);
    }

    if (mTriangleSSBO != 0) { glDeleteBuffers(1, &mTriangleSSBO); }
    glCreateBuffers(1, &mTriangleSSBO);
    glNamedBufferStorage(mTriangleSSBO,
                         triangleData.size() * sizeof(GPUTriangle),
                         triangleData.data(), 0);

    if (mBVHNodeSSBO != 0) { glDeleteBuffers(1, &mBVHNodeSSBO); }
    glCreateBuffers(1, &mBVHNodeSSBO);
    glNamedBufferStorage(mBVHNodeSSBO,
                         bvh.Nodes().size() * sizeof(accel::GPUNode),
                         bvh.Nodes().data(), 0);

    GLuint tex;
    glCreateTextures(GL_TEXTURE_3D, 1, &tex);
    glTextureStorage3D(tex, 1, GL_R16F, resolution, resolution, resolution);
    glTextureParameteri(tex, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTextureParameteri(tex, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameteri(tex, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(tex, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTextureParameteri(tex, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    mComputeShader->Use();
    glBindImageTexture(0, tex, 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_R16F);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, mTriangleSSBO);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, mBVHNodeSSBO);
    mComputeShader->SetInt("uTriangleCount", triangleCount);
    mComputeShader->SetInt("uBVHNodeCount", bvh.NodeCount());
    mComputeShader->SetVec3("uAABBMin", aabbMin);
    mComputeShader->SetVec3("uAABBMax", aabbMax);
    mComputeShader->SetInt("uResolution", resolution);

    auto sdfStart = std::chrono::steady_clock::now();
    int groups = (resolution + 3) / 4;
    glDispatchCompute(groups, groups, groups);
    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
    glFinish(); // wait so the timing reflects actual GPU work
    auto sdfEnd = std::chrono::steady_clock::now();
    double sdfMs = std::chrono::duration<double, std::milli>(sdfEnd - sdfStart).count();

    std::cout << "SDFGenerator: SDF generated in " << sdfMs << " ms. "
              << "AABB [" << aabbMin.x << "," << aabbMin.y << "," << aabbMin.z << "] - ["
              << aabbMax.x << "," << aabbMax.y << "," << aabbMax.z << "]" << std::endl;

    SDFData data;
    data.texture3D = tex;
    data.aabbMin = aabbMin;
    data.aabbMax = aabbMax;
    data.resolution = resolution;
    return data;
}

void SDFGenerator::Cleanup() {
    delete mComputeShader;
    mComputeShader = nullptr;
    if (mTriangleSSBO) {
        glDeleteBuffers(1, &mTriangleSSBO);
        mTriangleSSBO = 0;
    }
    if (mBVHNodeSSBO) {
        glDeleteBuffers(1, &mBVHNodeSSBO);
        mBVHNodeSSBO = 0;
    }
}
