#ifndef FRUSTUM_H
#define FRUSTUM_H

#include <glm/glm.hpp>
#include "Mesh.h"
#include "Model.h"

#include <algorithm>
#include <cfloat>

// Axis-Aligned Bounding Box (defined by minimum and maximum 3D corners)
struct AABB {
    glm::vec3 min = glm::vec3(0.0f);
    glm::vec3 max = glm::vec3(0.0f);

    AABB() = default;
    AABB(const glm::vec3& minPt, const glm::vec3& maxPt) : min(minPt), max(maxPt) {}

    glm::vec3 GetCenter() const {
        return (min + max) * 0.5f;
    }

    glm::vec3 GetSize() const {
        return max - min;
    }

    bool Intersects(const AABB& other) const {
        return (min.x <= other.max.x && max.x >= other.min.x) &&
               (min.y <= other.max.y && max.y >= other.min.y) &&
               (min.z <= other.max.z && max.z >= other.min.z);
    }

    bool Contains(const AABB& other) const {
        return (other.min.x >= min.x && other.max.x <= max.x) &&
               (other.min.y >= min.y && other.max.y <= max.y) &&
               (other.min.z >= min.z && other.max.z <= max.z);
    }

    // Transforms this local-space AABB by a world matrix and returns the enclosing world-space AABB
    AABB Transform(const glm::mat4& matrix) const {
        glm::vec3 corners[8] = {
            {min.x, min.y, min.z},
            {max.x, min.y, min.z},
            {min.x, max.y, min.z},
            {max.x, max.y, min.z},
            {min.x, min.y, max.z},
            {max.x, min.y, max.z},
            {min.x, max.y, max.z},
            {max.x, max.y, max.z}
        };

        glm::vec3 newMin(FLT_MAX);
        glm::vec3 newMax(-FLT_MAX);
        for (int i = 0; i < 8; ++i) {
            glm::vec3 transformed = glm::vec3(matrix * glm::vec4(corners[i], 1.0f));
            newMin = glm::min(newMin, transformed);
            newMax = glm::max(newMax, transformed);
        }
        return AABB(newMin, newMax);
    }

    // Computes tight local-space AABB from a single Mesh's vertices
    static AABB FromMesh(const Mesh& mesh) {
        if (mesh.vertices.empty())
            return AABB(glm::vec3(-0.5f), glm::vec3(0.5f));

        glm::vec3 bMin(FLT_MAX);
        glm::vec3 bMax(-FLT_MAX);
        for (const auto& v : mesh.vertices) {
            bMin = glm::min(bMin, v.Position);
            bMax = glm::max(bMax, v.Position);
        }
        return AABB(bMin, bMax);
    }

    // Computes tight local-space AABB across all meshes of a Model
    static AABB FromModel(const Model& model) {
        if (model.meshes.empty())
            return AABB(glm::vec3(-0.5f), glm::vec3(0.5f));

        glm::vec3 bMin(FLT_MAX);
        glm::vec3 bMax(-FLT_MAX);
        for (const auto& m : model.meshes) {
            for (const auto& v : m.vertices) {
                bMin = glm::min(bMin, v.Position);
                bMax = glm::max(bMax, v.Position);
            }
        }
        return AABB(bMin, bMax);
    }
};

// Result of testing a bounding box against the camera's View Frustum
enum class FrustumIntersection {
    OUTSIDE,
    INTERSECT,
    INSIDE
};

// Plane equation: dot(normal, P) + distance = 0 (with inward-pointing unit normal)
struct FrustumPlane {
    glm::vec3 normal = glm::vec3(0.0f, 1.0f, 0.0f);
    float distance = 0.0f;

    void Set(float a, float b, float c, float d) {
        glm::vec3 n(a, b, c);
        float len = glm::length(n);
        if (len > 0.00001f) {
            normal = n / len;
            distance = d / len;
        }
    }

    float DistanceToPoint(const glm::vec3& p) const {
        return glm::dot(normal, p) + distance;
    }
};

// Camera View Frustum composed of 6 planes (Left, Right, Bottom, Top, Near, Far)
class Frustum {
public:
    FrustumPlane planes[6];

    // Extracts the 6 frustum planes directly from Projection * View (Gribb-Hartmann method)
    void ExtractFromViewProjection(const glm::mat4& vp) {
        // In GLM, matrices are column-major: vp[col][row]
        // Row r = (vp[0][r], vp[1][r], vp[2][r], vp[3][r])

        // Left:   row3 + row0
        planes[0].Set(vp[0][3] + vp[0][0], vp[1][3] + vp[1][0], vp[2][3] + vp[2][0], vp[3][3] + vp[3][0]);
        // Right:  row3 - row0
        planes[1].Set(vp[0][3] - vp[0][0], vp[1][3] - vp[1][0], vp[2][3] - vp[2][0], vp[3][3] - vp[3][0]);
        // Bottom: row3 + row1
        planes[2].Set(vp[0][3] + vp[0][1], vp[1][3] + vp[1][1], vp[2][3] + vp[2][1], vp[3][3] + vp[3][1]);
        // Top:    row3 - row1
        planes[3].Set(vp[0][3] - vp[0][1], vp[1][3] - vp[1][1], vp[2][3] - vp[2][1], vp[3][3] - vp[3][1]);
        // Near:   row3 + row2
        planes[4].Set(vp[0][3] + vp[0][2], vp[1][3] + vp[1][2], vp[2][3] + vp[2][2], vp[3][3] + vp[3][2]);
        // Far:    row3 - row2
        planes[5].Set(vp[0][3] - vp[0][2], vp[1][3] - vp[1][2], vp[2][3] - vp[2][2], vp[3][3] - vp[3][2]);
    }

    // Tests an Axis-Aligned Bounding Box against all 6 frustum planes
    FrustumIntersection TestAABB(const AABB& box) const {
        bool allInside = true;

        for (int i = 0; i < 6; ++i) {
            const FrustumPlane& p = planes[i];

            // Positive vertex (corner furthest in the direction of the inward normal)
            glm::vec3 pVertex(
                (p.normal.x >= 0.0f) ? box.max.x : box.min.x,
                (p.normal.y >= 0.0f) ? box.max.y : box.min.y,
                (p.normal.z >= 0.0f) ? box.max.z : box.min.z
            );

            // If even the most-inside corner is outside this plane, the whole box is outside
            if (p.DistanceToPoint(pVertex) < 0.0f) {
                return FrustumIntersection::OUTSIDE;
            }

            // Negative vertex (corner furthest against the inward normal)
            glm::vec3 nVertex(
                (p.normal.x >= 0.0f) ? box.min.x : box.max.x,
                (p.normal.y >= 0.0f) ? box.min.y : box.max.y,
                (p.normal.z >= 0.0f) ? box.min.z : box.max.z
            );

            if (p.DistanceToPoint(nVertex) < 0.0f) {
                allInside = false;
            }
        }

        return allInside ? FrustumIntersection::INSIDE : FrustumIntersection::INTERSECT;
    }
};

#endif
