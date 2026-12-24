#include "app/placement.h"

#include <limits>

namespace helix {

Point freeSpot(Size screen, float spacing, const std::vector<Point>& cursors, Rect panel) {
    const Point center{screen.w / 2, screen.h * 0.45f};
    const float margin = spacing / 2;
    const Rect around = panel.inset(-margin);
    const int columns = static_cast<int>(screen.w / 2 / spacing);
    const int rows = static_cast<int>(screen.h / 2 / spacing) + 1;

    Point best = center;
    float bestDistance = std::numeric_limits<float>::max();
    for (int row = -rows; row <= rows; ++row) {
        for (int column = -columns; column <= columns; ++column) {
            const Point p = center + Point{static_cast<float>(column), static_cast<float>(row)} * spacing;
            const bool inside = p.x >= margin && p.y >= margin && p.x <= screen.w - margin &&
                                p.y <= screen.h - margin;
            const float distance = length(p - center);
            if (!inside || around.contains(p) || distance >= bestDistance) continue;
            const bool taken = std::any_of(cursors.begin(), cursors.end(), [&](Point other) {
                return length(other - p) < spacing * 0.9f;
            });
            if (taken) continue;
            best = p;
            bestDistance = distance;
        }
    }
    return best;
}

}  // namespace helix
