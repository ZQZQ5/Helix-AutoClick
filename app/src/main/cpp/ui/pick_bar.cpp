#include "ui/pick_bar.h"

#include "ui/painter.h"
#include "ui/theme.h"

namespace helix {
namespace {

// Cotes en dp.
constexpr float kWidth = 420;
constexpr float kHeight = 122;
constexpr float kMargin = 16;
constexpr float kButton = 46;
constexpr float kPadding = 14;

}  // namespace

PickBar PickBar::layout(const Metrics& metrics, bool onTop, const std::optional<Rect>& chosen) {
    PickBar l;
    const Size size = metrics.size;
    // Un écran très étroit réduit tout, plutôt que de couper un bouton ; très bas aussi : la barre doit
    // tenir en haut sans toucher sa place du bas.
    l.u = std::min({metrics.density, size.w / (300 + 2 * kMargin),
                    size.h / (2 * (kHeight + 3 * kMargin) + kMargin)});
    const float u = l.u;
    const float width = std::min(kWidth * u, size.w - 2 * kMargin * u);
    const auto at = [&](bool top) {
        const float y = top ? 3 * kMargin * u : size.h - (kHeight + 3 * kMargin) * u;
        return Rect{(size.w - width) / 2, y, width, kHeight * u};
    };
    const auto covers = [&](bool top) {
        const Rect taken = at(top).inset(-12 * u);
        return chosen && chosen->bottom() > taken.y && chosen->y < taken.bottom();
    };
    l.onTop = covers(onTop) && !covers(!onTop) ? !onTop : onTop;
    l.bar = at(l.onTop);
    l.move = {l.bar.right() - 48 * u, l.bar.y + 2 * u, 46 * u, 46 * u};
    const float left = l.bar.x + kPadding * u;
    const float half = (width - 2 * kPadding * u - 10 * u) / 2;
    const float buttonY = l.bar.bottom() - (kPadding + kButton) * u;
    l.cancel = {left, buttonY, half, kButton * u};
    l.confirm = {left + half + 10 * u, buttonY, half, kButton * u};
    return l;
}

PickBar::Button PickBar::hit(Point p, bool ready) const {
    if (ready && confirm.contains(p)) return Button::Confirm;
    return cancel.contains(p) ? Button::Cancel : move.contains(p) ? Button::Move : Button::None;
}

void PickBar::draw(Canvas& canvas, TextEngine& text, const Strings& strings, const std::string& title,
                   const std::string& hint, bool ready, Button pressed) const {
    canvas.shadow({bar.x, bar.y + 3 * u, bar.w, bar.h}, theme::kRadiusXl * u, 16 * u,
                  Color{0, 0, 0, 0.5f});
    const Painter p{canvas, text, u, u};
    p.framed(bar, theme::kRadiusXl, theme::kSurface);
    const Rect words{bar.x + kPadding * u, bar.y + 11 * u, move.x - bar.x - (kPadding + 4) * u, 0};
    p.label(title, theme::strong(15 * u), {words.x, words.y, words.w, 20 * u}, theme::kText);
    p.label(hint, theme::body(13 * u), {words.x, words.y + 20 * u, words.w, 18 * u}, theme::kTextDim);

    const Point center = move.center();
    canvas.circle(center, 15 * u, pressed == Button::Move ? theme::kSurface3 : theme::kSurface2);
    const float way = onTop ? 1.f : -1.f;
    for (const float side : {-1.f, 1.f}) {
        canvas.line(center + Point{side * 5 * u, -2.5f * way * u}, center + Point{0, 2.5f * way * u}, 1.8f * u,
                    theme::kText);
    }

    p.framed(cancel, theme::kRadiusLg, pressed == Button::Cancel ? theme::kSurface3 : theme::kSurface2);
    p.label(strings(Text::Cancel), theme::strong(15 * u), cancel.inset(6 * u), theme::kText, Align::Center);
    if (ready) {
        p.primary(confirm, strings(Text::Confirm), 15, pressed == Button::Confirm);
    } else {
        p.framed(confirm, theme::kRadiusLg, theme::kSurface2, theme::kLine);
        p.label(strings(Text::Confirm), theme::strong(15 * u), confirm.inset(6 * u),
                theme::kTextDim.fade(0.5f), Align::Center);
    }
}

}  // namespace helix
