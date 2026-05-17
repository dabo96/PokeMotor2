#pragma once

#include "Mesh.h"
#include "Model.h"
#include <memory>

class Primitives {
public:
    static Mesh CreateCubeMesh(float size = 1.0f, glm::vec3 color = glm::vec3(0.8f));
    static std::shared_ptr<Model> CreateCube(float size = 1.0f, glm::vec3 color = glm::vec3(0.8f));
    static Mesh CreatePlaneMesh(float width = 10.0f, float depth = 10.0f,
                               glm::vec3 color = glm::vec3(0.8f));
    static std::shared_ptr<Model> CreatePlane(float width = 10.0f, float depth = 10.0f,
                                              glm::vec3 color = glm::vec3(0.8f));
    static Mesh CreateSphereMesh(float radius = 0.5f, int sectors = 32, int stacks = 16,
                                 glm::vec3 color = glm::vec3(0.8f));
    static std::shared_ptr<Model> CreateSphere(float radius = 0.5f, int sectors = 32, int stacks = 16,
                                               glm::vec3 color = glm::vec3(0.8f));

    // PBR sphere with explicit metallic/roughness
    static std::shared_ptr<Model> CreatePBRSphere(float radius, int sectors, int stacks,
                                                  glm::vec3 color, float metallic, float roughness);

    // PBR plane (large flat surface) with explicit metallic/roughness
    static std::shared_ptr<Model> CreatePBRPlane(float width, float depth,
                                                 glm::vec3 color, float metallic, float roughness);

    // PBR cube with explicit metallic/roughness
    static std::shared_ptr<Model> CreatePBRCube(float size,
                                                glm::vec3 color, float metallic, float roughness);
};
