#pragma once
#include <glm/glm.hpp>
#include <glad/glad.h>
#include <vector>

class Shader;
class Camera;

class DebugDraw {
public:
    static DebugDraw& Instance();

    void Init();
    void Shutdown();

    // Queue primitives (accumulated per-frame, cleared after Render)
    void Line(const glm::vec3& from, const glm::vec3& to, const glm::vec3& color = glm::vec3(1, 1, 0));
    void AABB(const glm::vec3& min, const glm::vec3& max, const glm::vec3& color = glm::vec3(0, 1, 0));
    void Sphere(const glm::vec3& center, float radius, const glm::vec3& color = glm::vec3(0, 1, 1), int segments = 16);
    void Cross(const glm::vec3& center, float size, const glm::vec3& color = glm::vec3(1, 0, 0));
    void Grid(float spacing, int halfExtent, const glm::vec3& color = glm::vec3(0.3f));

    // Render all queued primitives and clear
    void Render(const glm::mat4& view, const glm::mat4& projection);

    void SetEnabled(bool e) { mEnabled = e; }
    bool IsEnabled() const { return mEnabled; }

private:
    DebugDraw() = default;

    struct DebugVertex {
        glm::vec3 position;
        glm::vec3 color;
    };

    bool mInitialized = false;
    bool mEnabled = true;

    GLuint mVAO = 0;
    GLuint mVBO = 0;
    Shader* mShader = nullptr;

    std::vector<DebugVertex> mVertices;

    static constexpr size_t MAX_VERTICES = 65536;
};
