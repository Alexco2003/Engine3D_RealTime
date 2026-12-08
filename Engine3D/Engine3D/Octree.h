#ifndef OCTREE_H
#define OCTREE_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "Frustum.h"
#include "SceneNode.h"
#include "Shader.h"

#include <memory>
#include <vector>

// Live telemetry returned by each Octree frustum query
struct OctreeStats {
    int totalObjects = 0;
    int renderedObjects = 0;
    int culledObjects = 0;
    int nodesTested = 0;
    int nodesCulled = 0;
    int totalOctreeNodes = 0;
};

// A single spatial cell in the Octree (splits recursively into 8 octants)
class OctreeNode {
public:
    AABB bounds;
    int depth;
    std::vector<SceneNode*> objects;
    std::unique_ptr<OctreeNode> children[8];

    OctreeNode(const AABB& box, int nodeDepth)
        : bounds(box), depth(nodeDepth) {
    }

    bool IsLeaf() const {
        return children[0] == nullptr;
    }

    // Inserts an object into the deepest octant that strictly contains its world AABB.
    // Objects straddling a split plane remain in this node (prevents duplicate draws).
    void Insert(SceneNode* obj, int maxDepth, size_t maxObjectsPerNode) {
        if (!bounds.Intersects(obj->worldBounds))
            return;

        if (IsLeaf()) {
            objects.push_back(obj);

            if (objects.size() > maxObjectsPerNode && depth < maxDepth) {
                Subdivide();

                // Redistribute objects that fit completely inside one of the 8 child octants
                std::vector<SceneNode*> remaining;
                for (SceneNode* existing : objects) {
                    int childIdx = FindContainingChild(existing->worldBounds);
                    if (childIdx != -1) {
                        children[childIdx]->Insert(existing, maxDepth, maxObjectsPerNode);
                    }
                    else {
                        remaining.push_back(existing);
                    }
                }
                objects = std::move(remaining);
            }
        }
        else {
            int childIdx = FindContainingChild(obj->worldBounds);
            if (childIdx != -1) {
                children[childIdx]->Insert(obj, maxDepth, maxObjectsPerNode);
            }
            else {
                objects.push_back(obj);
            }
        }
    }

    // Traverses the Octree against the camera Frustum:
    // - OUTSIDE: skips this entire subtree in O(1)
    // - INSIDE:  collects all objects in this subtree without further frustum tests
    // - INTERSECT: tests objects here and recurses into the 8 children
    void QueryFrustum(const Frustum& frustum,
                      std::vector<SceneNode*>& outVisible,
                      OctreeStats& stats,
                      bool parentCompletelyInside = false) const {
        bool nowInside = parentCompletelyInside;

        if (!parentCompletelyInside) {
            stats.nodesTested++;
            FrustumIntersection result = frustum.TestAABB(bounds);

            if (result == FrustumIntersection::OUTSIDE) {
                stats.nodesCulled++;
                return;
            }
            if (result == FrustumIntersection::INSIDE) {
                nowInside = true;
            }
        }

        // Collect visible objects stored directly in this node
        for (SceneNode* obj : objects) {
            if (nowInside || frustum.TestAABB(obj->worldBounds) != FrustumIntersection::OUTSIDE) {
                outVisible.push_back(obj);
            }
        }

        // Recurse into child octants
        if (!IsLeaf()) {
            for (int i = 0; i < 8; ++i) {
                children[i]->QueryFrustum(frustum, outVisible, stats, nowInside);
            }
        }
    }

    // Collects Octree cell boxes classified as visible vs culled for wireframe visualization
    void CollectWireframeBoxes(const Frustum& frustum,
                               std::vector<AABB>& visibleBoxes,
                               std::vector<AABB>& culledBoxes,
                               bool parentCompletelyInside = false) const {
        bool nowInside = parentCompletelyInside;

        if (!parentCompletelyInside) {
            FrustumIntersection res = frustum.TestAABB(bounds);
            if (res == FrustumIntersection::OUTSIDE) {
                culledBoxes.push_back(bounds);
                return;
            }
            if (res == FrustumIntersection::INSIDE) {
                nowInside = true;
            }
        }

        // Only draw leaf cells (or cells that hold objects) to keep wireframe clean & readable
        if (IsLeaf() || !objects.empty()) {
            visibleBoxes.push_back(bounds);
        }

        if (!IsLeaf()) {
            for (int i = 0; i < 8; ++i) {
                children[i]->CollectWireframeBoxes(frustum, visibleBoxes, culledBoxes, nowInside);
            }
        }
    }

    int CountNodes() const {
        int total = 1;
        if (!IsLeaf()) {
            for (int i = 0; i < 8; ++i) {
                total += children[i]->CountNodes();
            }
        }
        return total;
    }

private:
    // Splits this AABB into 8 equal sub-cubes (2x2x2)
    void Subdivide() {
        glm::vec3 c = bounds.GetCenter();
        glm::vec3 mn = bounds.min;
        glm::vec3 mx = bounds.max;

        children[0] = std::make_unique<OctreeNode>(AABB({mn.x, mn.y, mn.z}, {c.x,  c.y,  c.z }), depth + 1);
        children[1] = std::make_unique<OctreeNode>(AABB({c.x,  mn.y, mn.z}, {mx.x, c.y,  c.z }), depth + 1);
        children[2] = std::make_unique<OctreeNode>(AABB({mn.x, c.y,  mn.z}, {c.x,  mx.y, c.z }), depth + 1);
        children[3] = std::make_unique<OctreeNode>(AABB({c.x,  c.y,  mn.z}, {mx.x, mx.y, c.z }), depth + 1);
        children[4] = std::make_unique<OctreeNode>(AABB({mn.x, mn.y, c.z }, {c.x,  c.y,  mx.z}), depth + 1);
        children[5] = std::make_unique<OctreeNode>(AABB({c.x,  mn.y, c.z }, {mx.x, c.y,  mx.z}), depth + 1);
        children[6] = std::make_unique<OctreeNode>(AABB({mn.x, c.y,  c.z }, {c.x,  mx.y, mx.z}), depth + 1);
        children[7] = std::make_unique<OctreeNode>(AABB({c.x,  c.y,  c.z }, {mx.x, mx.y, mx.z}), depth + 1);
    }

    // Returns the index [0..7] of the child that completely contains box, or -1 if it straddles a boundary
    int FindContainingChild(const AABB& box) const {
        for (int i = 0; i < 8; ++i) {
            if (children[i]->bounds.Contains(box)) {
                return i;
            }
        }
        return -1;
    }
};

// Spatial Octree manager for Frustum Culling
class Octree {
public:
    std::unique_ptr<OctreeNode> root;
    int totalObjectCount = 0;
    int totalNodeCount = 0;

    void Build(const AABB& worldBounds,
               const std::vector<SceneNode*>& renderables,
               int maxDepth = 4,
               size_t maxObjectsPerNode = 4) {
        root = std::make_unique<OctreeNode>(worldBounds, 0);
        totalObjectCount = static_cast<int>(renderables.size());

        for (SceneNode* node : renderables) {
            root->Insert(node, maxDepth, maxObjectsPerNode);
        }
        totalNodeCount = root->CountNodes();
    }

    void Query(const Frustum& frustum,
               std::vector<SceneNode*>& outVisible,
               OctreeStats& stats) const {
        outVisible.clear();
        stats = OctreeStats{};
        stats.totalObjects = totalObjectCount;
        stats.totalOctreeNodes = totalNodeCount;

        if (!root)
            return;

        root->QueryFrustum(frustum, outVisible, stats);
        stats.renderedObjects = static_cast<int>(outVisible.size());
        stats.culledObjects = stats.totalObjects - stats.renderedObjects;
    }

    void CollectWireframeBoxes(const Frustum& frustum,
                               std::vector<AABB>& visibleBoxes,
                               std::vector<AABB>& culledBoxes) const {
        visibleBoxes.clear();
        culledBoxes.clear();
        if (root) {
            root->CollectWireframeBoxes(frustum, visibleBoxes, culledBoxes);
        }
    }
};

// Lightweight GPU wireframe renderer for visualizing Octree cells and AABBs
class WireframeBoxRenderer {
public:
    WireframeBoxRenderer()
        : lineShader("shaders/light_source.vert", "shaders/light_source.frag") {
        // Unit cube centered at (0,0,0) with side length 1.0 (12 edges = 24 line vertices)
        float vertices[] = {
            // Bottom square
            -0.5f, -0.5f, -0.5f,   0.5f, -0.5f, -0.5f,
             0.5f, -0.5f, -0.5f,   0.5f, -0.5f,  0.5f,
             0.5f, -0.5f,  0.5f,  -0.5f, -0.5f,  0.5f,
            -0.5f, -0.5f,  0.5f,  -0.5f, -0.5f, -0.5f,
            // Top square
            -0.5f,  0.5f, -0.5f,   0.5f,  0.5f, -0.5f,
             0.5f,  0.5f, -0.5f,   0.5f,  0.5f,  0.5f,
             0.5f,  0.5f,  0.5f,  -0.5f,  0.5f,  0.5f,
            -0.5f,  0.5f,  0.5f,  -0.5f,  0.5f, -0.5f,
            // Vertical pillars
            -0.5f, -0.5f, -0.5f,  -0.5f,  0.5f, -0.5f,
             0.5f, -0.5f, -0.5f,   0.5f,  0.5f, -0.5f,
             0.5f, -0.5f,  0.5f,   0.5f,  0.5f,  0.5f,
            -0.5f, -0.5f,  0.5f,  -0.5f,  0.5f,  0.5f
        };

        glGenVertexArrays(1, &VAO);
        glGenBuffers(1, &VBO);

        glBindVertexArray(VAO);
        glBindBuffer(GL_ARRAY_BUFFER, VBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
        glBindVertexArray(0);
    }

    ~WireframeBoxRenderer() {
        glDeleteVertexArrays(1, &VAO);
        glDeleteBuffers(1, &VBO);
    }

    void DrawBoxes(const std::vector<AABB>& boxes,
                   const glm::mat4& view,
                   const glm::mat4& projection,
                   const glm::vec3& color) {
        if (boxes.empty())
            return;

        lineShader.use();
        lineShader.setMat4("view", view);
        lineShader.setMat4("projection", projection);
        lineShader.setVec3("lightColor", color);

        glBindVertexArray(VAO);
        for (const AABB& box : boxes) {
            glm::mat4 model = glm::mat4(1.0f);
            model = glm::translate(model, box.GetCenter());
            model = glm::scale(model, box.GetSize());
            lineShader.setMat4("model", model);
            glDrawArrays(GL_LINES, 0, 24);
        }
        glBindVertexArray(0);
    }

private:
    Shader lineShader;
    unsigned int VAO = 0;
    unsigned int VBO = 0;
};

#endif
