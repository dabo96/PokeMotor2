#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>

class Model;
class Shader;

class SDFGenerator {
public:
    struct SDFData {
        GLuint texture3D = 0;
        glm::vec3 aabbMin{0.0f};
        glm::vec3 aabbMax{1.0f};
        int resolution = 64;
    };

    void Init();
    SDFData Generate(const Model& model, int resolution = 64, float padding = 0.1f);
    void Cleanup();

private:
    Shader* mComputeShader = nullptr;
    GLuint mTriangleSSBO = 0;
    GLuint mBVHNodeSSBO = 0;
};
