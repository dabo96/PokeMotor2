#include "Primitives.h"

static unsigned int CreateColorTexture(const glm::vec3& color);

Mesh Primitives::CreateCubeMesh(float size, glm::vec3 color) {
    float h = size * 0.5f;

    // Each face has 4 vertices with unique normals, tangents, and UVs
    std::vector<Vertex> vertices = {
        // Front face (+Z)
        {{-h, -h,  h}, { 0,  0,  1}, {0, 0}, { 1, 0, 0}, {0, 1, 0}},
        {{ h, -h,  h}, { 0,  0,  1}, {1, 0}, { 1, 0, 0}, {0, 1, 0}},
        {{ h,  h,  h}, { 0,  0,  1}, {1, 1}, { 1, 0, 0}, {0, 1, 0}},
        {{-h,  h,  h}, { 0,  0,  1}, {0, 1}, { 1, 0, 0}, {0, 1, 0}},
        // Back face (-Z)
        {{ h, -h, -h}, { 0,  0, -1}, {0, 0}, {-1, 0, 0}, {0, 1, 0}},
        {{-h, -h, -h}, { 0,  0, -1}, {1, 0}, {-1, 0, 0}, {0, 1, 0}},
        {{-h,  h, -h}, { 0,  0, -1}, {1, 1}, {-1, 0, 0}, {0, 1, 0}},
        {{ h,  h, -h}, { 0,  0, -1}, {0, 1}, {-1, 0, 0}, {0, 1, 0}},
        // Right face (+X)
        {{ h, -h,  h}, { 1,  0,  0}, {0, 0}, { 0, 0,-1}, {0, 1, 0}},
        {{ h, -h, -h}, { 1,  0,  0}, {1, 0}, { 0, 0,-1}, {0, 1, 0}},
        {{ h,  h, -h}, { 1,  0,  0}, {1, 1}, { 0, 0,-1}, {0, 1, 0}},
        {{ h,  h,  h}, { 1,  0,  0}, {0, 1}, { 0, 0,-1}, {0, 1, 0}},
        // Left face (-X)
        {{-h, -h, -h}, {-1,  0,  0}, {0, 0}, { 0, 0, 1}, {0, 1, 0}},
        {{-h, -h,  h}, {-1,  0,  0}, {1, 0}, { 0, 0, 1}, {0, 1, 0}},
        {{-h,  h,  h}, {-1,  0,  0}, {1, 1}, { 0, 0, 1}, {0, 1, 0}},
        {{-h,  h, -h}, {-1,  0,  0}, {0, 1}, { 0, 0, 1}, {0, 1, 0}},
        // Top face (+Y)
        {{-h,  h,  h}, { 0,  1,  0}, {0, 0}, { 1, 0, 0}, {0, 0,-1}},
        {{ h,  h,  h}, { 0,  1,  0}, {1, 0}, { 1, 0, 0}, {0, 0,-1}},
        {{ h,  h, -h}, { 0,  1,  0}, {1, 1}, { 1, 0, 0}, {0, 0,-1}},
        {{-h,  h, -h}, { 0,  1,  0}, {0, 1}, { 1, 0, 0}, {0, 0,-1}},
        // Bottom face (-Y)
        {{-h, -h, -h}, { 0, -1,  0}, {0, 0}, { 1, 0, 0}, {0, 0, 1}},
        {{ h, -h, -h}, { 0, -1,  0}, {1, 0}, { 1, 0, 0}, {0, 0, 1}},
        {{ h, -h,  h}, { 0, -1,  0}, {1, 1}, { 1, 0, 0}, {0, 0, 1}},
        {{-h, -h,  h}, { 0, -1,  0}, {0, 1}, { 1, 0, 0}, {0, 0, 1}},
    };

    std::vector<unsigned int> indices = {
         0,  1,  2,   2,  3,  0,  // Front
         4,  5,  6,   6,  7,  4,  // Back
         8,  9, 10,  10, 11,  8,  // Right
        12, 13, 14,  14, 15, 12,  // Left
        16, 17, 18,  18, 19, 16,  // Top
        20, 21, 22,  22, 23, 20,  // Bottom
    };

    std::vector<TextureInfo> textures;
    textures.push_back({ CreateColorTexture(color), "texture_diffuse", "_generated_" });
    return Mesh(std::move(vertices), std::move(indices), std::move(textures));
}

std::shared_ptr<Model> Primitives::CreateCube(float size, glm::vec3 color) {
    std::vector<Mesh> meshes;
    meshes.push_back(CreateCubeMesh(size, color));
    return std::make_shared<Model>(std::move(meshes));
}

static unsigned int CreateColorTexture(const glm::vec3& color) {
    unsigned int tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    unsigned char data[] = {
        (unsigned char)(color.r * 255),
        (unsigned char)(color.g * 255),
        (unsigned char)(color.b * 255),
        255
    };
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return tex;
}

Mesh Primitives::CreatePlaneMesh(float width, float depth, glm::vec3 color) {
    float hw = width * 0.5f;
    float hd = depth * 0.5f;

    std::vector<Vertex> vertices = {
        {{-hw, 0, -hd}, {0, 1, 0}, {0, 0},       {1, 0, 0}, {0, 0, 1}},
        {{ hw, 0, -hd}, {0, 1, 0}, {width, 0},    {1, 0, 0}, {0, 0, 1}},
        {{ hw, 0,  hd}, {0, 1, 0}, {width, depth}, {1, 0, 0}, {0, 0, 1}},
        {{-hw, 0,  hd}, {0, 1, 0}, {0, depth},    {1, 0, 0}, {0, 0, 1}},
    };

    std::vector<unsigned int> indices = {
        0, 3, 2,  0, 2, 1,
    };

    std::vector<TextureInfo> textures;
    textures.push_back({ CreateColorTexture(color), "texture_diffuse", "_generated_" });

    return Mesh(std::move(vertices), std::move(indices), std::move(textures));
}

std::shared_ptr<Model> Primitives::CreatePlane(float width, float depth, glm::vec3 color) {
    std::vector<Mesh> meshes;
    meshes.push_back(CreatePlaneMesh(width, depth, color));
    return std::make_shared<Model>(std::move(meshes));
}

Mesh Primitives::CreateSphereMesh(float radius, int sectors, int stacks, glm::vec3 color) {
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;

    float sectorStep = 2.0f * 3.14159265f / sectors;
    float stackStep = 3.14159265f / stacks;

    for (int i = 0; i <= stacks; i++) {
        float stackAngle = 3.14159265f / 2.0f - i * stackStep; // from pi/2 to -pi/2
        float xy = radius * std::cos(stackAngle);
        float z = radius * std::sin(stackAngle);

        for (int j = 0; j <= sectors; j++) {
            float sectorAngle = j * sectorStep;

            float x = xy * std::cos(sectorAngle);
            float y = xy * std::sin(sectorAngle);

            glm::vec3 pos(x, z, y);
            glm::vec3 normal = glm::normalize(pos);
            glm::vec2 uv((float)j / sectors, (float)i / stacks);

            // Tangent along the sector direction
            glm::vec3 tangent(-std::sin(sectorAngle), 0.0f, std::cos(sectorAngle));
            glm::vec3 bitangent = glm::cross(normal, tangent);

            vertices.push_back({pos, normal, uv, tangent, bitangent});
        }
    }

    for (int i = 0; i < stacks; i++) {
        int k1 = i * (sectors + 1);
        int k2 = k1 + sectors + 1;
        for (int j = 0; j < sectors; j++, k1++, k2++) {
            if (i != 0) {
                indices.push_back(k1);
                indices.push_back(k2);
                indices.push_back(k1 + 1);
            }
            if (i != stacks - 1) {
                indices.push_back(k1 + 1);
                indices.push_back(k2);
                indices.push_back(k2 + 1);
            }
        }
    }

    std::vector<TextureInfo> textures;
    textures.push_back({ CreateColorTexture(color), "texture_diffuse", "_generated_" });

    return Mesh(std::move(vertices), std::move(indices), std::move(textures));
}

std::shared_ptr<Model> Primitives::CreateSphere(float radius, int sectors, int stacks, glm::vec3 color) {
    std::vector<Mesh> meshes;
    meshes.push_back(CreateSphereMesh(radius, sectors, stacks, color));
    return std::make_shared<Model>(std::move(meshes));
}

static unsigned int CreateValueTexture(float value) {
    unsigned int tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    unsigned char v = (unsigned char)(value * 255.0f);
    unsigned char data[] = { v, v, v, 255 };
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return tex;
}

// 1x1 ARM texture (AO=R, Roughness=G, Metallic=B) for glTF-style PBR.
static unsigned int CreateARMTexture(float metallic, float roughness) {
    unsigned int armTex;
    glGenTextures(1, &armTex);
    glBindTexture(GL_TEXTURE_2D, armTex);
    unsigned char ao8 = 255;
    unsigned char r8 = (unsigned char)(roughness * 255.0f);
    unsigned char m8 = (unsigned char)(metallic * 255.0f);
    unsigned char data[] = { ao8, r8, m8, 255 };
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return armTex;
}

std::shared_ptr<Model> Primitives::CreatePBRSphere(float radius, int sectors, int stacks,
                                                    glm::vec3 color, float metallic, float roughness) {
    auto model = CreateSphere(radius, sectors, stacks, color);
    model->meshes[0].textures.push_back({ CreateARMTexture(metallic, roughness),
                                           "texture_metallic_roughness", "_generated_" });
    return model;
}

std::shared_ptr<Model> Primitives::CreatePBRPlane(float width, float depth,
                                                   glm::vec3 color, float metallic, float roughness) {
    auto model = CreatePlane(width, depth, color);
    model->meshes[0].textures.push_back({ CreateARMTexture(metallic, roughness),
                                           "texture_metallic_roughness", "_generated_" });
    return model;
}

std::shared_ptr<Model> Primitives::CreatePBRCube(float size,
                                                  glm::vec3 color, float metallic, float roughness) {
    auto model = CreateCube(size, color);
    model->meshes[0].textures.push_back({ CreateARMTexture(metallic, roughness),
                                           "texture_metallic_roughness", "_generated_" });
    return model;
}
