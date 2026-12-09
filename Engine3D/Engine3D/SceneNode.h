#ifndef SCENE_NODE_H
#define SCENE_NODE_H

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "Mesh.h"
#include "Model.h"
#include "Shader.h"
#include "Frustum.h"

#include <iostream>
#include <memory>
#include <string>
#include <vector>

// Local spatial transform for a node (Translation, Rotation in degrees, Scale)
struct Transform {
    glm::vec3 position = glm::vec3(0.0f);
    glm::vec3 rotation = glm::vec3(0.0f); // Euler angles in degrees (X = pitch, Y = yaw, Z = roll)
    glm::vec3 scale = glm::vec3(1.0f);

    // Builds the local transformation matrix in standard T * R * S order
    glm::mat4 GetLocalMatrix() const {
        glm::mat4 mat = glm::mat4(1.0f);
        mat = glm::translate(mat, position);
        mat = glm::rotate(mat, glm::radians(rotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
        mat = glm::rotate(mat, glm::radians(rotation.x), glm::vec3(1.0f, 0.0f, 0.0f));
        mat = glm::rotate(mat, glm::radians(rotation.z), glm::vec3(0.0f, 0.0f, 1.0f));
        mat = glm::scale(mat, scale);
        return mat;
    }
};

// A single node in the hierarchical 3D Scene Graph.
// Each node can hold a Model, a procedural Mesh, or act as an empty pivot/group node (equivalent to gameObject in Unity).
class SceneNode {
public:
    std::string name;
    Transform localTransform;
    Transform initialTransform; // Original transform loaded from XML (for "Reset to XML Default")
    glm::mat4 worldMatrix = glm::mat4(1.0f);

    // Hierarchy links
    SceneNode* parent = nullptr;
    std::vector<std::unique_ptr<SceneNode>> children;

    // Optional renderable data (shared_ptr allows multiple nodes to reuse the same GPU geometry)
    std::shared_ptr<Model> model;
    std::shared_ptr<Mesh> mesh;
    std::string modelPath; // Kept for debugging / XML serialization

    // Default material fallback (used if the attached mesh/model has no .mtl material,
    // or forces the color when overrideMaterialColor is true, e.g. via XML color="...")
    glm::vec3 fallbackColor = glm::vec3(0.8f, 0.8f, 0.8f);
    glm::vec3 fallbackSpecular = glm::vec3(0.5f, 0.5f, 0.5f);
    float fallbackShininess = 32.0f;
    bool overrideMaterialColor = false;

    // Optional per-node shader override (e.g. basic_unlit for untextured Milestone 1 props)
    Shader* overrideShader = nullptr;
    bool visible = true;

    // Bounding volumes for spatial partitioning & Frustum/Octree Culling
    AABB localBounds;
    AABB worldBounds;
    bool hasBounds = false;

    explicit SceneNode(const std::string& nodeName)
        : name(nodeName) {
    }

    // Attaches a child node and returns a non-owning pointer for convenient setup
    SceneNode* AddChild(std::unique_ptr<SceneNode> child) {
        child->parent = this;
        SceneNode* ptr = child.get();
        children.push_back(std::move(child));
        return ptr;
    }

    // Convenience helper to create and attach a child node in one call
    SceneNode* CreateChild(const std::string& childName) {
        return AddChild(std::make_unique<SceneNode>(childName));
    }

    // Recursively searches the subtree for a node by name
    SceneNode* FindNode(const std::string& targetName) {
        if (name == targetName)
            return this;
        for (auto& child : children) {
            if (SceneNode* found = child->FindNode(targetName))
                return found;
        }
        return nullptr;
    }

    // Computes local-space AABB from the attached Model or Mesh (call after assigning model/mesh)
    void ComputeLocalBounds() {
        if (model) {
            localBounds = AABB::FromModel(*model);
            hasBounds = true;
        }
        else if (mesh) {
            localBounds = AABB::FromMesh(*mesh);
            hasBounds = true;
        }
        else {
            hasBounds = false;
        }
    }

    // Recursively propagates transforms down the hierarchy:
    // WorldMatrix(child) = WorldMatrix(parent) * LocalMatrix(child)
    void Update(const glm::mat4& parentWorldMatrix = glm::mat4(1.0f)) {
        worldMatrix = parentWorldMatrix * localTransform.GetLocalMatrix();
        if (hasBounds) {
            worldBounds = localBounds.Transform(worldMatrix);
        }
        for (auto& child : children) {
            child->Update(worldMatrix);
        }
    }

    // Draws ONLY this node (without recursing into children) - used by Octree culling
    void DrawSingle(Shader& shader) const {
        if (!visible || (!model && !mesh))
            return;

        Shader& activeShader = overrideShader ? *overrideShader : shader;
        if (overrideShader) {
            activeShader.use();
        }

        activeShader.setMat4("model", worldMatrix);
        if (!overrideShader) {
            activeShader.setVec3("material.ambient", fallbackColor);
            activeShader.setVec3("material.diffuse", fallbackColor);
            activeShader.setVec3("material.specular", fallbackSpecular);
            activeShader.setFloat("material.shininess", fallbackShininess);
        }

        if (model) {
            model->Draw(activeShader, overrideMaterialColor);
        }
        if (mesh) {
            mesh->Draw(activeShader, overrideMaterialColor);
        }

        if (overrideShader) {
            shader.use();
        }
    }

    // Recursively renders this node (if it has a model or mesh) and all its children
    void Draw(Shader& shader) const {
        if (!visible)
            return;
        DrawSingle(shader);
        for (const auto& child : children) {
            child->Draw(shader);
        }
    }

    // Collects all renderable nodes in this subtree (used to populate the Octree)
    void CollectRenderables(std::vector<SceneNode*>& outNodes) {
        if (!visible)
            return;
        if (model || mesh) {
            if (!hasBounds) {
                ComputeLocalBounds();
                worldBounds = localBounds.Transform(worldMatrix);
            }
            outNodes.push_back(this);
        }
        for (auto& child : children) {
            child->CollectRenderables(outNodes);
        }
    }

    // Returns total number of nodes in this subtree
    size_t CountNodes() const {
        size_t total = 1;
        for (const auto& child : children) {
            total += child->CountNodes();
        }
        return total;
    }

    // Prints the hierarchy tree to stdout for debugging / presentation
    void PrintHierarchy(int depth = 0) const {
        for (int i = 0; i < depth; ++i) {
            std::cout << (i == depth - 1 ? "  |-- " : "  |   ");
        }
        std::cout << name;
        if (!modelPath.empty()) {
            std::cout << " [" << modelPath << "]";
        }
        else if (mesh) {
            std::cout << " [Procedural Mesh]";
        }
        else {
            std::cout << " [Group/Pivot]";
        }
        std::cout << "\n";

        for (const auto& child : children) {
            child->PrintHierarchy(depth + 1);
        }
    }
};

#endif
