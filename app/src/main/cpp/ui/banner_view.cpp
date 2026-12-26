#include "ui/banner_view.h"

#include "ui/icons.h"
#include "ui/painter.h"

namespace helix {
namespace {

// Cotes en dp.
constexpr float kWidth = 320;
constexpr float kHeight = 60;
constexpr float kMargin = 10;     // Place pour l'ombre.
constexpr float kStatusBar = 26;  // Sans encoche, la barre d'état occupe à peu près cela.
constexpr float kPad = 14;
constexpr float kBadge = 16;  // Rayon.
constexpr float kSeconds = 2.4f;

}  // namespace

Rect BannerView::bounds(Size screen, Insets cutout, float density) {
    const float width = std::min((kWidth + 2 * kMargin) * density, screen.w);
    return {std::round((screen.w - width) / 2), std::max(cutout.top, kStatusBar * density),
            std::round(width), std::round((kHeight + 2 * kMargin) * density)};
}

void BannerView::show(Message message) {
    message_ = std::move(message);
    left_ = kSeconds;
}

bool BannerView::draw(Canvas& canvas, const Metrics& metrics, bool animate, float dt) {
    left_ = std::max(0.f, left_ - dt);
    shown_.to(left_ > 0 ? 1.f : 0.f);
    if (animate) {
        shown_.step(dt, 0.01f);
    } else {
        shown_.snap(shown_.target());
    }
    canvas.clear({0, 0, 0, 0});
    const float shown = shown_.value();
    if (shown <= 0) return false;

    const float u = metrics.density;
    const float su = u * std::min(metrics.fontScale, 1.3f);
    const Rect card{kMargin * u, kMargin * u - (1 - shown) * 26 * u,
                    metrics.size.w - 2 * kMargin * u, kHeight * u};
    const float radius = theme::kRadiusXl * u;
    canvas.shadow({card.x, card.y + 2 * u, card.w, card.h}, radius, 7 * u,
                  Color{0, 0, 0, 0.5f * shown});
    canvas.roundRect(card, radius, theme::kSurface.fade(shown));
    canvas.roundRectOutline(card, radius, hairline(u), theme::kLineStrong.fade(shown));

    const Color accent = message_.good ? theme::kGreen : theme::kRed;
    const Point badge{card.x + (kPad + kBadge) * u, card.center().y};
    canvas.circle(badge, kBadge * u, accent.fade(0.16f * shown));
    if (message_.good) {
        icons::check(canvas, badge, 0.95f * u, accent.fade(shown));
    } else {
        icons::cross(canvas, badge, u, accent.fade(shown));
    }

    const Painter p{canvas, text_, u, su};
    const float left = badge.x + (kBadge + 12) * u;
    const float room = card.right() - kPad * u - left;
    const float title = 20 * su;
    const float detail = 18 * su;
    const float top = card.center().y - (title + detail) / 2;
    p.label(message_.title, theme::strong(15 * su), {left, top, room, title},
            theme::kText.fade(shown));
    p.label(message_.detail, theme::body(13 * su), {left, top + title, room, detail},
            theme::kTextDim.fade(shown));
    return true;
}

}  // namespace helix
