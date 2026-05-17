#pragma once
#include <glm/glm.hpp>
#include <glad/glad.h>
#include <string>
#include <vector>

static constexpr int MAX_BONE_INFLUENCE = 4;

struct Vertex {
    glm::vec3 Position;
    glm::vec3 Normal;
    glm::vec2 TexCoords;
    glm::vec3 Tangent;
    glm::vec3 Bitangent;

    // Skeletal animation data
    int BoneIDs[MAX_BONE_INFLUENCE] = {-1, -1, -1, -1};
    float Weights[MAX_BONE_INFLUENCE] = {0.0f, 0.0f, 0.0f, 0.0f};
};

struct TextureInfo {
    unsigned int id;
    std::string type; // "texture_diffuse", "texture_normal", "texture_metallic", "texture_roughness", "texture_ao"
    std::string path;
};

class Shader;

class Mesh {
public:
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;
    std::vector<TextureInfo> textures;
    unsigned int VAO;

    Mesh(std::vector<Vertex> vertices, std::vector<unsigned int> indices, std::vector<TextureInfo> textures);
    void Draw(Shader& shader) const;

private:
    unsigned int VBO, EBO;
    void SetupMesh();
};
