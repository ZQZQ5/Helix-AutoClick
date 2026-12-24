#include "ui/trajectory.h"

#include "ui/theme.h"

namespace helix {
namespace {

// Cotes en dp.
constexpr float kClear = 18;  // Autour de chaque bout.
constexpr float kPitch = 9;
constexpr float kDot = 1.7f;
constexpr float kRim = 0.9f;

}  // namespace

void drawTrajectory(Canvas& canvas, const Trajectory& path, float u) {
    const Point way = path.to - path.from;
    const float far = length(way);
    const float drawn = far - 2 * kClear * u;
    if (drawn < 0) return;
    const Point ahead = way * (1 / far);
    // Un nombre entier d'intervalles : autant de vide à chaque bout.
    const int gaps = static_cast<int>(drawn / (kPitch * u));
    const float first = (far - static_cast<float>(gaps) * kPitch * u) / 2;
    for (int i = 0; i <= gaps; ++i) {
        const float at = first + static_cast<float>(i) * kPitch * u;
        const float alpha = 0.4f + 0.6f * at / far;
        const Point dot = path.from + ahead * at;
        canvas.circle(dot, (kDot + kRim) * u, theme::kBackground.fade(0.6f * alpha));
        canvas.circle(dot, kDot * u, path.color.fade(alpha));
    }
}

}  // namespace helix
