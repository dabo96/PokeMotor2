#include "Mesh.h"
#include "Shader.h"

Mesh::Mesh(std::vector<Vertex> vertices, std::vector<unsigned int> indices, std::vector<TextureInfo> textures)
    : vertices(std::move(vertices)), indices(std::move(indices)), textures(std::move(textures))
{
    SetupMesh();
}

void Mesh::SetupMesh() {
    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);
    glGenBuffers(1, &EBO);

    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), &vertices[0], GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), &indices[0], GL_STATIC_DRAW);

    // Position
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    // Normal
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Normal));
    // TexCoords
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, TexCoords));
    // Tangent
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Tangent));
    // Bitangent
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Bitangent));

    // Bone IDs (integer attribute)
    glEnableVertexAttribArray(5);
    glVertexAttribIPointer(5, 4, GL_INT, sizeof(Vertex), (void*)offsetof(Vertex, BoneIDs));
    // Bone Weights
    glEnableVertexAttribArray(6);
    glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Weights));

    glBindVertexArray(0);
}

void Mesh::Draw(Shader& shader) const {
    // Fixed texture unit layout:
    // 0 = diffuse, 1 = normal, 2 = metallic, 3 = roughness, 4 = ao
    // Default textures should already be bound by the Renderer before drawing.
    // We only override the units for which we have actual textures.

    bool hasDiffuse = false, hasNormal = false, hasMetallic = false, hasRoughness = false, hasAO = false;
    bool hasMetallicRoughness = false;

    for (unsigned int i = 0; i < textures.size(); i++) {
        const std::string& name = textures[i].type;
        int unit = -1;
        if (name == "texture_diffuse") { unit = 0; hasDiffuse = true; }
        else if (name == "texture_normal") { unit = 1; hasNormal = true; }
        else if (name == "texture_metallic") { unit = 2; hasMetallic = true; }
        else if (name == "texture_roughness") { unit = 3; hasRoughness = true; }
        else if (name == "texture_ao") { unit = 4; hasAO = true; }
        else if (name == "texture_metallic_roughness") {
            // glTF combined texture: bind to unit 5
            unit = 5;
            hasMetallicRoughness = true;
        }

        if (unit >= 0) {
            glActiveTexture(GL_TEXTURE0 + unit);
            glBindTexture(GL_TEXTURE_2D, textures[i].id);
        }
    }

    // Tell the shader which textures are available
    shader.SetBool("hasDiffuseMap", hasDiffuse);
    shader.SetBool("hasNormalMap", hasNormal);
    shader.SetBool("hasMetallicMap", hasMetallic);
    shader.SetBool("hasRoughnessMap", hasRoughness);
    shader.SetBool("hasAOMap", hasAO);
    shader.SetBool("hasMetallicRoughnessMap", hasMetallicRoughness);

    glBindVertexArray(VAO);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indices.size()), GL_UNSIGNED_INT, 0);
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
}
