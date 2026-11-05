#pragma once
#include "../geometry/Math.h"
#include <vector>
#include <algorithm>
#include <limits>

namespace clo3d {

struct AABB {
    Vec3 minPt{ std::numeric_limits<float>::max() };
    Vec3 maxPt{ std::numeric_limits<float>::lowest() };

    void expand(const Vec3& p) {
        minPt = glm::min(minPt, p);
        maxPt = glm::max(maxPt, p);
    }
};

struct BVHNodeCPP {
    AABB bounds;
    int leftChild = -1;
    int rightChild = -1;
    int triStart = -1;
    int triCount = 0;

    bool isLeaf() const { return triCount > 0; }
};

class BodyCollisionBVHCPP {
public:
    void build(const std::vector<Vec3>& vertices, const std::vector<uint32_t>& indices) {
        m_vertices = vertices;
        m_indices = indices;
        m_nodes.clear();
        m_triIndices.resize(indices.size() / 3);
        for (size_t i = 0; i < m_triIndices.size(); ++i) m_triIndices[i] = static_cast<int>(i);

        if (m_triIndices.empty()) return;
        m_rootIdx = buildRecursive(0, static_cast<int>(m_triIndices.size()));
    }

    Vec3 queryClosestPoint(const Vec3& p, float margin, Vec3& outNormal, float& outPenetration) const {
        outPenetration = 0.0f;
        outNormal = Vec3(0.0f, 1.0f, 0.0f);
        if (m_nodes.empty()) return p;

        float minSqDist = 1e9f;
        Vec3 closestP = p;

        std::vector<int> stack;
        stack.push_back(m_rootIdx);

        while (!stack.empty()) {
            int nodeIdx = stack.back();
            stack.pop_back();
            const auto& node = m_nodes[nodeIdx];

            if (node.isLeaf()) {
                for (int i = 0; i < node.triCount; ++i) {
                    int triIdx = m_triIndices[node.triStart + i];
                    Vec3 v0 = m_vertices[m_indices[triIdx * 3]];
                    Vec3 v1 = m_vertices[m_indices[triIdx * 3 + 1]];
                    Vec3 v2 = m_vertices[m_indices[triIdx * 3 + 2]];

                    Vec3 n = glm::cross(v1 - v0, v2 - v0);
                    float l = glm::length(n);
                    if (l < 1e-6f) continue;
                    n /= l;

                    float distP = glm::dot(p - v0, n);
                    Vec3 proj = p - distP * n;
                    float dSq = glm::distance2(p, proj);

                    if (dSq < minSqDist) {
                        minSqDist = dSq;
                        closestP = proj;
                        outNormal = n;
                    }
                }
            } else {
                stack.push_back(node.leftChild);
                stack.push_back(node.rightChild);
            }
        }

        float dist = std::sqrt(minSqDist);
        if (dist < margin) {
            outPenetration = margin - dist;
        }
        return closestP;
    }

private:
    int buildRecursive(int start, int count) {
        int nodeIdx = static_cast<int>(m_nodes.size());
        m_nodes.emplace_back();

        AABB bounds;
        for (int i = 0; i < count; ++i) {
            int tri = m_triIndices[start + i];
            bounds.expand(m_vertices[m_indices[tri * 3]]);
            bounds.expand(m_vertices[m_indices[tri * 3 + 1]]);
            bounds.expand(m_vertices[m_indices[tri * 3 + 2]]);
        }
        m_nodes[nodeIdx].bounds = bounds;

        if (count <= 8) {
            m_nodes[nodeIdx].triStart = start;
            m_nodes[nodeIdx].triCount = count;
            return nodeIdx;
        }

        int mid = start + count / 2;
        m_nodes[nodeIdx].leftChild = buildRecursive(start, count / 2);
        m_nodes[nodeIdx].rightChild = buildRecursive(mid, count - count / 2);
        return nodeIdx;
    }

    std::vector<Vec3> m_vertices;
    std::vector<uint32_t> m_indices;
    std::vector<int> m_triIndices;
    std::vector<BVHNodeCPP> m_nodes;
    int m_rootIdx = -1;
};

} // namespace clo3d
