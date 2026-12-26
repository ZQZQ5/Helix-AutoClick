#include "ui/picker_view.h"

#include <utility>

#include "ui/painter.h"
#include "ui/theme.h"

namespace helix {
namespace {

// Cotes en dp.
constexpr float kBarWidth = 420;
constexpr float kBarHeight = 124;
constexpr float kBarMargin = 16;
constexpr float kButton = 46;
constexpr float kPadding = 14;
constexpr float kLoupe = 66;
constexpr float kLoupeGap = 44;  // Entre le point visé et le bord de la loupe : la place du doigt.
constexpr float kPixels = 11;    // Pixels d'écran visibles dans la largeur de la loupe.

}  // namespace

void PickerView::open(Layer image, Point start, bool place) {
    image_ = std::move(image);
    place_ = place;
    pressed_ = Button::None;
    aiming_ = false;
    aim(start);
}

void PickerView::close() { image_ = Layer{}; }

void PickerView::aim(Point at) {
    aim_ = {clampSafe(at.x, 0, static_cast<float>(image_.width() - 1)),
            clampSafe(at.y, 0, static_cast<float>(image_.height() - 1))};
    rgb_ = readColor_(image_, aim_);
}

PickerView::Layout PickerView::layout(const Metrics& metrics) const {
    Layout l;
    const Size size = metrics.size;
    // Un écran très étroit réduit tout, plutôt que de couper un bouton.
    l.u = std::min({metrics.density, size.w / (300 + 2 * kBarMargin),
                    size.h / (kBarHeight + 2 * (kLoupe + kBarMargin))});
    const float u = l.u;

    const float width = std::min(kBarWidth * u, size.w - 2 * kBarMargin * u);
    l.bar = {(size.w - width) / 2, size.h - (kBarHeight + 3 * kBarMargin) * u, width, kBarHeight * u};
    // La barre laisse la place quand on vise en bas de l'écran.
    if (aim_.y > l.bar.y - kLoupeGap * u) l.bar.y = 3 * kBarMargin * u;
    const float inner = width - 2 * kPadding * u;
    const float left = l.bar.x + kPadding * u;
    const float buttonY = l.bar.bottom() - (kPadding + kButton) * u;
    const float half = (inner - 10 * u) / 2;
    l.swatch = {left, l.bar.y + kPadding * u, 34 * u, 34 * u};
    l.cancel = {left, buttonY, half, kButton * u};
    l.confirm = {left + half + 10 * u, buttonY, half, kButton * u};

    // Au-dessus du doigt ; en dessous s'il n'y a pas la place, et toujours en entier à l'écran.
    l.loupeRadius = kLoupe * u;
    const float reach = (kLoupe + kLoupeGap) * u;
    const float edge = (kLoupe + 10) * u;
    const bool above = aim_.y - reach >= edge;
    l.loupe = {clampSafe(aim_.x, edge, size.w - edge), aim_.y + (above ? -reach : reach)};
    return l;
}

PickerView::Button PickerView::hit(const Layout& l, Point p) {
    if (l.confirm.contains(p)) return Button::Confirm;
    if (l.cancel.contains(p)) return Button::Cancel;
    return Button::None;
}

// --- Dessin ------------------------------------------------------------------------------------

void PickerView::draw(Canvas& canvas, const Metrics& metrics, const UiState& state) {
    canvas.clear(theme::kBackground);
    if (image_.width() == 0) return;
    canvas.copy(image_, 0, 0);
    const Layout l = layout(metrics);
    drawBar(canvas, l, state);
    drawLoupe(canvas, l);
}

void PickerView::drawLoupe(Canvas& canvas, const Layout& l) const {
    const float u = l.u;
    // Le point visé, cerclé de sombre et de clair pour rester visible sur toutes les couleurs.
    canvas.ring(aim_, 7 * u, 3.4f * u, theme::kBackground.fade(0.8f));
    canvas.ring(aim_, 7 * u, 1.6f * u, theme::kWhite);

    const float cell = 2 * l.loupeRadius / kPixels;
    // Un filet clair autour de l'anneau : une couleur sombre sur un écran sombre reste lisible.
    canvas.circle(l.loupe, l.loupeRadius + 10.5f * u, theme::kBackground);
    canvas.circle(l.loupe, l.loupeRadius + 9 * u, theme::kTextDim);
    canvas.circle(l.loupe, l.loupeRadius + 7.5f * u, Color::hex(rgb_));
    canvas.circle(l.loupe, l.loupeRadius + 1.5f * u, theme::kBackground);
    canvas.magnify(image_, aim_, l.loupe, l.loupeRadius, cell);
    const Rect pixel = Rect::around(l.loupe, cell, cell);
    canvas.roundRectOutline(pixel.inset(-1.5f * u), 2 * u, 3 * u, theme::kBackground);
    canvas.roundRectOutline(pixel.inset(-0.5f * u), 1.5f * u, 1.5f * u, theme::kWhite);
}

void PickerView::drawBar(Canvas& canvas, const Layout& l, const UiState& state) {
    const float u = l.u;
    const float line = hairline(u);
    canvas.shadow({l.bar.x, l.bar.y + 3 * u, l.bar.w, l.bar.h}, theme::kRadiusXl * u, 16 * u,
                  Color{0, 0, 0, 0.5f});
    canvas.roundRect(l.bar, theme::kRadiusXl * u, theme::kSurface);
    canvas.roundRectOutline(l.bar, theme::kRadiusXl * u, line, theme::kLineStrong);

    const float x = place_ ? l.swatch.x : l.swatch.right() + 12 * u;
    if (place_) {
        text_.draw(canvas, state.strings(Text::PlaceTitle), theme::strong(16 * u), {x, l.swatch.y + 14 * u},
                   theme::kText);
    } else {
        canvas.roundRect(l.swatch, theme::kRadiusMd * u, Color::hex(rgb_));
        canvas.roundRectOutline(l.swatch, theme::kRadiusMd * u, line, theme::kWhite.fade(0.25f));
        text_.draw(canvas, hexCode(rgb_), theme::tag(16 * u), {x, l.swatch.y + 14 * u}, theme::kText);
    }
    TextStyle hint = theme::body(13 * u);
    const float room = l.bar.right() - kPadding * u - x;
    const std::string message = state.strings(place_ ? Text::PlaceHint : Text::PickerHint);
    const float wide = text_.mask(message, hint).advance;
    if (wide > room) hint.size *= room / wide;
    text_.draw(canvas, message, hint, {x, l.swatch.bottom() - 1 * u}, theme::kTextDim);

    const auto button = [&](const Rect& r, Button which, Text label, Color fill, Color pressed) {
        canvas.roundRect(r, theme::kRadiusLg * u, pressed_ == which ? pressed : fill);
        text_.draw(canvas, state.strings(label), theme::strong(15 * u),
                   r.center() + Point{0, 5.4f * u}, theme::kWhite, Align::Center);
    };
    button(l.cancel, Button::Cancel, Text::Cancel, theme::kSurface2, theme::kSurface3);
    canvas.roundRectOutline(l.cancel, theme::kRadiusLg * u, line, theme::kLineStrong);
    button(l.confirm, Button::Confirm, Text::Confirm, theme::kBlue, theme::kBlueLow);
}

// --- Toucher -----------------------------------------------------------------------------------

void PickerView::touch(const TouchEvent& event, const Metrics& metrics) {
    if (image_.width() == 0) return;
    const Layout l = layout(metrics);
    switch (event.action) {
        case TouchAction::Down:
            pressed_ = hit(l, event.local);
            if (pressed_ != Button::None || l.bar.contains(event.local)) break;
            aiming_ = true;
            // Attrapé près du point, il garde son écart avec le doigt : on affine sans qu'il
            // saute. Ailleurs, il vient sous le doigt.
            grabOffset_ = aim_ - event.local;
            if (length(grabOffset_) > 40 * l.u) grabOffset_ = {};
            aim(event.local + grabOffset_);
            break;
        case TouchAction::Move:
            if (aiming_) aim(event.local + grabOffset_);
            if (pressed_ != Button::None && hit(l, event.local) != pressed_) pressed_ = Button::None;
            break;
        case TouchAction::Up:
        case TouchAction::Cancel: {
            aiming_ = false;
            const Button button = std::exchange(pressed_, Button::None);
            if (event.action == TouchAction::Cancel || button == Button::None) break;
            // En dernier : l'appli ferme la pipette pendant cet appel.
            actions_.closeColorPicker(button == Button::Confirm ? std::optional(ColorPick{rgb_, aim_})
                                                                : std::nullopt);
            break;
        }
    }
}

}  // namespace helix
