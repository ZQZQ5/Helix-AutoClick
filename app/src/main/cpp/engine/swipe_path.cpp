#include "engine/swipe_path.h"

#include <algorithm>
#include <cmath>

namespace helix {
namespace {

// En pixels. Au plus court, sauf si cela ferait trop de points : glissement vif, longue attente.
constexpr float kMinSway = 1;
constexpr float kMaxSway = 4;
constexpr float kEnoughTurns = 2'000;

// Ajoute des allers-retours autour de `from`, longs de `distance` en tout, et finit en `from`.
void sway(std::vector<Point>& path, Point from, Point direction, float distance, float room) {
    if (distance <= 0) return;
    const float reach =
        std::min(room, std::clamp(distance / (2 * kEnoughTurns), kMinSway, kMaxSway));
    const int turns = static_cast<int>(std::ceil(distance / (2 * reach)));
    const Point aside = from + direction * (distance / (2 * static_cast<float>(turns)));
    for (int i = 0; i < turns; ++i) {
        path.push_back(aside);
        path.push_back(from);
    }
}

}  // namespace

std::vector<Point> strokePath(const Stroke& stroke) {
    std::vector<Point> path{stroke.at};
    if (!stroke.swipe) return path;
    const Swipe& swipe = *stroke.swipe;
    const Millis moving = stroke.press - swipe.holdStart - swipe.holdEnd;
    const Point way = swipe.to - stroke.at;
    const float far = length(way);
    if (far <= 0 || moving.count() <= 0) return path;  // Les deux bouts se touchent.

    const float speed = far / static_cast<float>(moving.count());
    const Point ahead = way * (1 / far);
    sway(path, stroke.at, ahead, speed * static_cast<float>(swipe.holdStart.count()), far);
    path.push_back(swipe.to);
    sway(path, swipe.to, ahead * -1.f, speed * static_cast<float>(swipe.holdEnd.count()), far);
    return path;
}

}  // namespace helix
