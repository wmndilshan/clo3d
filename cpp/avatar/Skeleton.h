#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <cmath>
#include "../geometry/Math.h"

namespace clo3d {

struct Quaternion {
    float w = 1.0f, x = 0.0f, y = 0.0f, z = 0.0f;

    Quaternion() = default;
    Quaternion(float w, float x, float y, float z) : w(w), x(x), y(y), z(z) {}

    static Quaternion identity() { return Quaternion(1.0f, 0.0f, 0.0f, 0.0f); }

    static Quaternion slerp(const Quaternion& q1, const Quaternion& q2, float t) {
        float cosHalfTheta = q1.w * q2.w + q1.x * q2.x + q1.y * q2.y + q1.z * q2.z;
        Quaternion end = q2;
        if (cosHalfTheta < 0.0f) {
            end = Quaternion(-q2.w, -q2.x, -q2.y, -q2.z);
            cosHalfTheta = -cosHalfTheta;
        }

        if (cosHalfTheta >= 1.0f) {
            return q1;
        }

        float halfTheta = std::acos(cosHalfTheta);
        float sinHalfTheta = std::sqrt(1.0f - cosHalfTheta * cosHalfTheta);
        if (std::abs(sinHalfTheta) < 0.001f) {
            return Quaternion(
                q1.w * (1.0f - t) + end.w * t,
                q1.x * (1.0f - t) + end.x * t,
                q1.y * (1.0f - t) + end.y * t,
                q1.z * (1.0f - t) + end.z * t
            );
        }

        float ratioA = std::sin((1.0f - t) * halfTheta) / sinHalfTheta;
        float ratioB = std::sin(t * halfTheta) / sinHalfTheta;
        return Quaternion(
            q1.w * ratioA + end.w * ratioB,
            q1.x * ratioA + end.x * ratioB,
            q1.y * ratioA + end.y * ratioB,
            q1.z * ratioA + end.z * ratioB
        );
    }
};

struct JointTransform {
    Vec3 translation = Vec3(0.0f, 0.0f, 0.0f);
    Quaternion rotation = Quaternion::identity();
    Vec3 scale = Vec3(1.0f, 1.0f, 1.0f);
};

struct JointNode {
    std::string jointId;
    std::string parentId;
    std::vector<std::string> childrenIds;
    JointTransform bindLocalTransform;
    JointTransform currentLocalTransform;
    Mat4 worldMatrix = Mat4::identity();
    Mat4 inverseBindMatrix = Mat4::identity();
};

class Skeleton {
public:
    Skeleton() = default;

    void addJoint(const std::string& jointId, const std::string& parentId, const JointTransform& bindLocal) {
        JointNode node;
        node.jointId = jointId;
        node.parentId = parentId;
        node.bindLocalTransform = bindLocal;
        node.currentLocalTransform = bindLocal;
        m_joints[jointId] = node;
        m_jointOrder.push_back(jointId);

        if (!parentId.empty() && m_joints.count(parentId)) {
            m_joints[parentId].childrenIds.push_back(jointId);
        }
    }

    void updateGlobalTransforms() {
        for (const auto& jId : m_jointOrder) {
            auto& node = m_joints[jId];
            Mat4 localMat = Mat4::identity(); // Translation + Quaternion Rotation matrix
            localMat.m[0][3] = node.currentLocalTransform.translation.x;
            localMat.m[1][3] = node.currentLocalTransform.translation.y;
            localMat.m[2][3] = node.currentLocalTransform.translation.z;

            if (!node.parentId.empty() && m_joints.count(node.parentId)) {
                node.worldMatrix = m_joints[node.parentId].worldMatrix * localMat;
            } else {
                node.worldMatrix = localMat;
            }
        }
    }

    JointNode* getJoint(const std::string& jointId) {
        auto it = m_joints.find(jointId);
        return it != m_joints.end() ? &it->second : nullptr;
    }

    const std::vector<std::string>& getJointOrder() const { return m_jointOrder; }

private:
    std::unordered_map<std::string, JointNode> m_joints;
    std::vector<std::string> m_jointOrder;
};

} // namespace clo3d
