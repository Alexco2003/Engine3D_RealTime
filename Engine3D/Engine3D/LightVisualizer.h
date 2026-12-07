#ifndef LIGHT_VISUALIZER_H
#define LIGHT_VISUALIZER_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "Mesh.h"
#include "Shader.h"

#include <vector>
#include <cmath>

// Visual helper that renders a glowing sphere at the light position
// plus a 3D arrow pointing toward the target (e.g. origin) so you can
// clearly see where the light is and which direction its main rays travel.
class LightVisualizer {
public:
    LightVisualizer()
        : lightShader("shaders/light_source.vert", "shaders/light_source.frag"),
          sphereMesh(createSphereMesh(0.18f, 16, 24)),
          arrowMesh(createArrowMesh(0.18f, 0.55f, 0.045f, 0.28f, 0.12f, 16)) {
    }

    // Draws the light sphere (colored with lightColor) at lightPos
    // and the direction arrow (colored with the inverse of lightColor for guaranteed contrast)
    void Draw(const glm::mat4& view,
              const glm::mat4& projection,
              const glm::vec3& lightPos,
              const glm::vec3& lightColor = glm::vec3(1.0f, 1.0f, 1.0f),
              const glm::vec3& targetPos = glm::vec3(0.0f, 0.0f, 0.0f),
              float scale = 1.0f) {
        lightShader.use();
        lightShader.setMat4("view", view);
        lightShader.setMat4("projection", projection);

        glm::vec3 sphereColor = glm::clamp(lightColor, glm::vec3(0.0f), glm::vec3(1.0f));

        // Invert the sphere color so the arrow always stands out against the sphere.
        // If lightColor is close to mid-gray (~0.5), fall back to a high-contrast color.
        glm::vec3 arrowColor = glm::vec3(1.0f) - sphereColor;
        if (glm::length(arrowColor - sphereColor) < 0.35f) {
            arrowColor = glm::vec3(1.0f, 0.35f, 0.0f);
        }

        // 1. Draw the glowing light sphere using the actual light color
        glm::mat4 sphereModel = glm::mat4(1.0f);
        sphereModel = glm::translate(sphereModel, lightPos);
        sphereModel = glm::scale(sphereModel, glm::vec3(scale));
        lightShader.setMat4("model", sphereModel);
        lightShader.setVec3("lightColor", sphereColor);
        sphereMesh.Draw(lightShader);

        // 2. Build an orientation matrix whose +Z axis points from lightPos to targetPos
        glm::vec3 diff = targetPos - lightPos;
        if (glm::length(diff) > 0.0001f) {
            glm::vec3 dir = glm::normalize(diff);
            glm::vec3 worldUp = (std::abs(glm::dot(dir, glm::vec3(0.0f, 1.0f, 0.0f))) > 0.99f)
                ? glm::vec3(1.0f, 0.0f, 0.0f)
                : glm::vec3(0.0f, 1.0f, 0.0f);

            glm::vec3 right = glm::normalize(glm::cross(worldUp, dir));
            glm::vec3 up = glm::cross(dir, right);

            glm::mat4 arrowModel(1.0f);
            arrowModel[0] = glm::vec4(right * scale, 0.0f);
            arrowModel[1] = glm::vec4(up * scale, 0.0f);
            arrowModel[2] = glm::vec4(dir * scale, 0.0f);
            arrowModel[3] = glm::vec4(lightPos, 1.0f);

            lightShader.setMat4("model", arrowModel);
            lightShader.setVec3("lightColor", arrowColor);
            arrowMesh.Draw(lightShader);
        }
    }

private:
    Shader lightShader;
    Mesh sphereMesh;
    Mesh arrowMesh;

    // Procedurally generates a UV sphere centered at (0, 0, 0)
    static Mesh createSphereMesh(float radius, int stacks, int sectors) {
        const float PI = 3.14159265359f;
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        std::vector<Texture> emptyTextures;

        for (int i = 0; i <= stacks; ++i) {
            float stackAngle = PI / 2.0f - i * (PI / stacks); // From +pi/2 to -pi/2
            float xy = radius * std::cos(stackAngle);
            float y = radius * std::sin(stackAngle);

            for (int j = 0; j <= sectors; ++j) {
                float sectorAngle = j * (2.0f * PI / sectors);
                float x = xy * std::cos(sectorAngle);
                float z = xy * std::sin(sectorAngle);

                Vertex v;
                v.Position = glm::vec3(x, y, z);
                v.Normal = glm::normalize(v.Position);
                v.TexCoords = glm::vec2((float)j / sectors, (float)i / stacks);
                vertices.push_back(v);
            }
        }

        for (int i = 0; i < stacks; ++i) {
            int k1 = i * (sectors + 1);
            int k2 = k1 + sectors + 1;
            for (int j = 0; j < sectors; ++j, ++k1, ++k2) {
                if (i != 0) {
                    indices.push_back(k1);
                    indices.push_back(k2);
                    indices.push_back(k1 + 1);
                }
                if (i != (stacks - 1)) {
                    indices.push_back(k1 + 1);
                    indices.push_back(k2);
                    indices.push_back(k2 + 1);
                }
            }
        }

        return Mesh(vertices, indices, emptyTextures);
    }

    // Procedurally generates a 3D arrow (cylinder shaft + cone tip) pointing along +Z
    static Mesh createArrowMesh(float startZ,
                                float shaftLength,
                                float shaftRadius,
                                float headLength,
                                float headRadius,
                                int segments) {
        const float PI = 3.14159265359f;
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        std::vector<Texture> emptyTextures;

        float z0 = startZ;
        float z1 = startZ + shaftLength;
        float zTip = z1 + headLength;

        // --- Cylinder shaft ---
        unsigned int shaftBase = static_cast<unsigned int>(vertices.size());
        for (int i = 0; i <= segments; ++i) {
            float angle = i * (2.0f * PI / segments);
            float c = std::cos(angle);
            float s = std::sin(angle);

            Vertex v0;
            v0.Position = glm::vec3(shaftRadius * c, shaftRadius * s, z0);
            v0.Normal = glm::vec3(c, s, 0.0f);
            v0.TexCoords = glm::vec2(0.0f);
            vertices.push_back(v0);

            Vertex v1;
            v1.Position = glm::vec3(shaftRadius * c, shaftRadius * s, z1);
            v1.Normal = glm::vec3(c, s, 0.0f);
            v1.TexCoords = glm::vec2(0.0f);
            vertices.push_back(v1);
        }

        for (int i = 0; i < segments; ++i) {
            unsigned int a = shaftBase + i * 2;
            unsigned int b = a + 1;
            unsigned int c = a + 2;
            unsigned int d = a + 3;
            indices.push_back(a); indices.push_back(b); indices.push_back(c);
            indices.push_back(c); indices.push_back(b); indices.push_back(d);
        }

        // --- Cone head ---
        unsigned int tipIndex = static_cast<unsigned int>(vertices.size());
        Vertex tip;
        tip.Position = glm::vec3(0.0f, 0.0f, zTip);
        tip.Normal = glm::vec3(0.0f, 0.0f, 1.0f);
        tip.TexCoords = glm::vec2(0.0f);
        vertices.push_back(tip);

        unsigned int baseCenterIndex = static_cast<unsigned int>(vertices.size());
        Vertex baseCenter;
        baseCenter.Position = glm::vec3(0.0f, 0.0f, z1);
        baseCenter.Normal = glm::vec3(0.0f, 0.0f, -1.0f);
        baseCenter.TexCoords = glm::vec2(0.0f);
        vertices.push_back(baseCenter);

        unsigned int ringStart = static_cast<unsigned int>(vertices.size());
        for (int i = 0; i <= segments; ++i) {
            float angle = i * (2.0f * PI / segments);
            float c = std::cos(angle);
            float s = std::sin(angle);

            Vertex v;
            v.Position = glm::vec3(headRadius * c, headRadius * s, z1);
            v.Normal = glm::normalize(glm::vec3(c, s, 0.5f));
            v.TexCoords = glm::vec2(0.0f);
            vertices.push_back(v);
        }

        for (int i = 0; i < segments; ++i) {
            unsigned int cur = ringStart + i;
            unsigned int next = ringStart + i + 1;
            // Cone side
            indices.push_back(cur);
            indices.push_back(next);
            indices.push_back(tipIndex);
            // Cone base cap
            indices.push_back(baseCenterIndex);
            indices.push_back(next);
            indices.push_back(cur);
        }

        return Mesh(vertices, indices, emptyTextures);
    }
};

#endif
