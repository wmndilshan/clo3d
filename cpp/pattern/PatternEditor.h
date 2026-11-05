#pragma once
#include "../garment/Panel.h"

namespace clo3d {

class PatternEditor {
public:
    void moveControlPoint(Panel& panel, size_t index, const Vec2& delta) {
        if (index < panel.boundary.points.size()) {
            panel.boundary.points[index] += delta;
        }
    }
};

} // namespace clo3d
