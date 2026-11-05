#ifndef CLO3D_TEMPORAL_COLLISION_BUFFER_H
#define CLO3D_TEMPORAL_COLLISION_BUFFER_H

#include <vector>
#include <cmath>
#include <string>
#include <unordered_map>

namespace clo3d {
namespace temporal {

struct ContactManifold {
    int particleId;
    int avatarVertexId;
    float distance;
    float normal[3];
    float relativeVelocity[3];
    float frictionState;
};

class TemporalCollisionBuffer {
public:
    TemporalCollisionBuffer() = default;

    void recordContact(const ContactManifold& contact) {
        m_contacts.push_back(contact);
    }

    void clear() {
        m_contacts.clear();
    }

    size_t getContactCount() const {
        return m_contacts.size();
    }

    float computeAveragePenetration() const {
        if (m_contacts.empty()) return 0.0f;
        float totalPen = 0.0f;
        for (const auto& c : m_contacts) {
            if (c.distance < 0.0f) {
                totalPen += std::abs(c.distance);
            }
        }
        return totalPen / static_cast<float>(m_contacts.size());
    }

private:
    std::vector<ContactManifold> m_contacts;
};

} // namespace temporal
} // namespace clo3d

#endif // CLO3D_TEMPORAL_COLLISION_BUFFER_H
