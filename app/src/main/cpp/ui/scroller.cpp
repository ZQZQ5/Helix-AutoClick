#include "ui/scroller.h"

#include "ui/theme.h"

namespace helix {
namespace {

constexpr float kSlowest = 40;  // En pixels par seconde : en dessous, plus d'élan.
constexpr float kFade = 22;     // En dp.

}  // namespace

void Scroller::limit(float max) {
    max_ = max;
    if (position_.value() > max) position_.snap(max);
    if (position_.target() > max) position_.to(max);
}

bool Scroller::hold() {
    const bool gliding = position_.moving();
    position_.snap(position_.value());
    velocity_ = 0;
    dragging_ = false;
    return gliding;
}

void Scroller::grab(float y) {
    dragging_ = true;
    grabbedY_ = y;
    grabbedAt_ = last_ = position_.value();
}

void Scroller::drag(float y) { position_.snap(clampSafe(grabbedAt_ + grabbedY_ - y, 0, max_)); }

void Scroller::release(bool glide) {
    dragging_ = false;
    if (glide) position_.to(clampSafe(position_.value() + velocity_ / kGlide, 0, max_));
}

bool Scroller::step(float dt, bool animate) {
    if (!animate) {
        position_.snap(position_.target());
        return false;
    }
    if (!dragging_) {
        position_.step(dt, 0.5f);
        return position_.moving();
    }
    // Mesure la vitesse du doigt, pour l'élan qui suivra.
    if (dt <= 0) return false;
    const float now = (position_.value() - last_) / dt;
    last_ = position_.value();
    velocity_ += (now - velocity_) * (1 - std::exp(-dt * 25));
    // Un doigt immobile perd son élan : encore quelques images, puis plus rien à redessiner.
    if (std::fabs(velocity_) < kSlowest) velocity_ = 0;
    return velocity_ != 0;
}

void Scroller::drawEdges(Canvas& view, float u) const {
    const float w = static_cast<float>(view.width());
    const float h = static_cast<float>(view.height());
    const float fade = std::min(kFade * u, max_ - offset());
    for (float y = 0; y < fade; ++y) {
        view.roundRect({0, h - 1 - y, w, 1}, 0,
                       theme::kSurface.fade(fade / (kFade * u) * (1 - y / fade)));
    }
    if (max_ <= 0) return;
    const float shown = h / (h + max_);
    const Rect rail{w - 3 * u, 4 * u, 2 * u, h - 8 * u};
    view.roundRect({rail.x, rail.y + rail.h * (1 - shown) * offset() / max_, rail.w,
                    rail.h * shown},
                   u, theme::kLineStrong);
}

}  // namespace helix
