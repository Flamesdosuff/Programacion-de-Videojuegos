#ifndef MESH_H
#define MESH_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <string>
#include <vector>
#include "Shader.h"

struct Vertex
{
    glm::vec3 Position  = glm::vec3(0.0f);
    glm::vec3 Normal    = glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec2 TexCoords = glm::vec2(0.0f);
    glm::vec4 Color     = glm::vec4(1.0f);
};

struct PBRMaterial
{
    glm::vec4 baseColorFactor = glm::vec4(1.0f);
    glm::vec3 emissiveFactor  = glm::vec3(0.0f);
    float metallicFactor      = 0.0f;
    float roughnessFactor     = 0.7f;
    unsigned int baseColorTex = 0;
    unsigned int emissiveTex  = 0;
    bool alphaBlend           = false;
    bool doubleSided          = true;
};

class Mesh
{
public:
    std::vector<Vertex>       vertices;
    std::vector<unsigned int> indices;
    PBRMaterial               material;
    std::string               name;
    unsigned int              VAO = 0;

    Mesh() = default;

    Mesh(std::vector<Vertex> verts, std::vector<unsigned int> inds, const PBRMaterial& mat, const std::string& meshName = "")
        : vertices(std::move(verts)), indices(std::move(inds)), material(mat), name(meshName)
    {
        setupMesh();
    }

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    Mesh(Mesh&& other) noexcept
        : vertices(std::move(other.vertices)),
          indices(std::move(other.indices)),
          material(other.material),
          name(std::move(other.name)),
          VAO(other.VAO),
          VBO(other.VBO),
          EBO(other.EBO)
    {
        other.VAO = 0;
        other.VBO = 0;
        other.EBO = 0;
    }

    Mesh& operator=(Mesh&& other) noexcept
    {
        if (this != &other)
        {
            cleanup();
            vertices = std::move(other.vertices);
            indices  = std::move(other.indices);
            material = other.material;
            name     = std::move(other.name);
            VAO      = other.VAO;
            VBO      = other.VBO;
            EBO      = other.EBO;
            other.VAO = 0;
            other.VBO = 0;
            other.EBO = 0;
        }
        return *this;
    }

    ~Mesh()
    {
        cleanup();
    }

    void Draw(Shader& shader) const
    {
        if (VAO == 0 || indices.empty())
            return;

        shader.setVec4("baseColorFactor", material.baseColorFactor);
        shader.setVec3("emissiveFactor", material.emissiveFactor);
        shader.setFloat("metallicFactor", material.metallicFactor);
        shader.setFloat("roughnessFactor", material.roughnessFactor);
        shader.setInt("isAlphaBlend", material.alphaBlend ? 1 : 0);

        if (material.baseColorTex != 0)
        {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, material.baseColorTex);
            shader.setInt("baseColorMap", 0);
            shader.setInt("hasBaseColorMap", 1);
        }
        else
        {
            shader.setInt("hasBaseColorMap", 0);
        }

        if (material.emissiveTex != 0)
        {
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, material.emissiveTex);
            shader.setInt("emissiveMap", 1);
            shader.setInt("hasEmissiveMap", 1);
        }
        else
        {
            shader.setInt("hasEmissiveMap", 0);
        }

        glBindVertexArray(VAO);
        glDrawElements(GL_TRIANGLES, static_cast<unsigned int>(indices.size()), GL_UNSIGNED_INT, 0);
        glBindVertexArray(0);
        glActiveTexture(GL_TEXTURE0);
    }

private:
    unsigned int VBO = 0;
    unsigned int EBO = 0;

    void setupMesh()
    {
        if (vertices.empty() || indices.empty())
            return;

        glGenVertexArrays(1, &VAO);
        glGenBuffers(1, &VBO);
        glGenBuffers(1, &EBO);

        glBindVertexArray(VAO);

        glBindBuffer(GL_ARRAY_BUFFER, VBO);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);

        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);

        // 0: Position
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Position));

        // 1: Normal
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Normal));

        // 2: TexCoords
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, TexCoords));

        // 3: Vertex Color
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Color));

        glBindVertexArray(0);
    }

    void cleanup()
    {
        if (EBO != 0) { glDeleteBuffers(1, &EBO); EBO = 0; }
        if (VBO != 0) { glDeleteBuffers(1, &VBO); VBO = 0; }
        if (VAO != 0) { glDeleteVertexArrays(1, &VAO); VAO = 0; }
    }
};

#endif
