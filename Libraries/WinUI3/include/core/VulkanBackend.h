#pragma once
#include "core/RenderBackend.h"

// Phase G1 — Vulkan backend skeleton.
// NOTE: This file declares the API surface; implementation is deferred and is
// expected to live on a separate branch. Add `Core/VulkanBackend.cpp` to the
// build only after the implementation is complete (it is intentionally NOT in
// CMakeLists.txt yet so the main build stays clean).
//
// Recommended scaffolding when implementing:
//   - One VkPipeline per ShaderType
//   - Triple-buffered VkBuffer for vertices/indices (Vulkan-native)
//   - VkDescriptorSet pool keyed by texture handle
//   - One VkRenderPass per viewport
//   - SPIR-V shaders compiled offline via shaderc/glslangValidator

namespace FluentUI {

class VulkanBackend : public RenderBackend {
public:
    VulkanBackend() = default;
    ~VulkanBackend() override = default;

    bool Init(void* windowHandle, void* existingContext = nullptr) override;
    void Shutdown() override;
    void BeginFrame(const Color& clearColor) override;
    void EndFrame() override;
    void SetViewport(int width, int height) override;

    void PushClipRect(int x, int y, int width, int height) override;
    void PopClipRect() override;

    void* CreateTexture(int width, int height, const void* data, bool alphaOnly = false) override;
    void UpdateTexture(void* textureHandle, int x, int y, int width, int height, const void* data) override;
    void DeleteTexture(void* textureHandle) override;

    void DrawBatch(ShaderType type, const RenderVertex* vertices, size_t vertexCount,
                   const unsigned int* indices, size_t indexCount,
                   void* textureHandle, const float* projectionMatrix,
                   const Color& textColor = {1, 1, 1, 1}) override;
    void DrawLines(const RenderVertex* vertices, size_t vertexCount,
                   float width, const float* projectionMatrix) override;
};

} // namespace FluentUI
