#include "ui/panel_view.h"

#include "ui/icons.h"
#include "ui/logo.h"
#include "ui/painter.h"

namespace helix {
namespace {

// Cotes en dp, depuis le coin de la fenêtre.
constexpr float kMargin = 8;  // Place pour l'ombre et le halo.
constexpr float kBodyWidth = 56;
constexpr float kWindowWidth = kBodyWidth + 2 * kMargin;
constexpr float kLogoTop = kMargin;
constexpr float kLogoHeight = 48;
constexpr float kRunTop = kLogoTop + kLogoHeight;
constexpr float kRunHeight = 56;
constexpr float kSettingsTop = kRunTop + kRunHeight;
constexpr float kSettingsHeight = 46;
constexpr float kHideTop = kSettingsTop + kSettingsHeight;
constexpr float kHideHeight = 44;
constexpr float kWindowHeight = kHideTop + kHideHeight + kMargin;

constexpr float kBadge = 7.5f;  // Rayon de la pastille « nouvelle version ».
constexpr float kPill = 36;  // Côté de la pastille du mode mini.

float lerp(float a, float b, float t) { return a + (b - a) * t; }

Rect lerp(Rect a, Rect b, float t) {
    return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.w, b.w, t), lerp(a.h, b.h, t)};
}

}  // namespace

float PanelView::unit(Size screen, float density, int size) {
    constexpr float kScale[] = {0.82f, 1.f, 1.25f};
    const float shortSideDp = std::min(screen.w, screen.h) / density;
    const float large = shortSideDp >= 600 ? 1.15f : 1.f;  // Tablettes et pliables ouverts.
    return std::min(density * kScale[size] * large, screen.h * 0.92f / kWindowHeight);
}

Size PanelView::windowSize(float u, bool compact) {
    const float pill = kPill + 2 * kMargin;
    return {std::round((compact ? pill : kWindowWidth) * u),
            std::round((compact ? pill : kWindowHeight) * u)};
}

Rect PanelView::area(Button button, float u) {
    float top = 0;
    float height = 0;
    switch (button) {
        case Button::Logo: top = kLogoTop, height = kLogoHeight; break;
        case Button::Run: top = kRunTop, height = kRunHeight; break;
        case Button::Settings: top = kSettingsTop, height = kSettingsHeight; break;
        case Button::Hide: top = kHideTop, height = kHideHeight; break;
        case Button::None: break;
    }
    return {kMargin * u, top * u, kBodyWidth * u, height * u};
}

PanelView::Button PanelView::hit(Point p, float u, bool compact) {
    if (compact) return Button::Logo;
    for (const Button b : {Button::Logo, Button::Run, Button::Settings, Button::Hide}) {
        if (area(b, u).contains(p)) return b;
    }
    return Button::None;
}

bool PanelView::draw(Canvas& canvas, const Metrics& metrics, const UiState& state, float dt,
                     float u) {
    active_.to(state.running ? 1.f : 0.f);
    folded_.to(state.config.compact ? 1.f : 0.f);
    badge_.to(state.update && state.update->pending() ? 1.f : 0.f);
    if (first_ || !state.animate) {
        active_.snap(active_.target());
        folded_.snap(folded_.target());
        badge_.snap(badge_.target());
        first_ = false;
    } else {
        active_.step(dt);
        folded_.step(dt, 0.01f);
        badge_.step(dt);
    }
    const float active = active_.value();
    // La fenêtre déjà réduite à la pastille ne contient plus la place du panneau ouvert.
    const bool small = metrics.size.h < windowSize(u, false).h * 0.8f;
    const float folded = small ? 1.f : folded_.value();

    // La pastille reste contre le bord de l'écran où le panneau est rangé.
    const float pillX =
        !small && state.panelOnRight ? kMargin + kBodyWidth - kPill : kMargin;
    const Rect open{kMargin * u, kMargin * u, kBodyWidth * u, (kWindowHeight - 2 * kMargin) * u};
    const Rect pill{pillX * u, kMargin * u, kPill * u, kPill * u};
    const Rect body = lerp(open, pill, folded);
    const float radius = lerp(theme::kRadiusXl, 11, folded) * u;
    const float line = hairline(u);

    canvas.clear({0, 0, 0, 0});
    // L'ombre du site au repos, un halo bleu pendant les clics.
    canvas.shadow({body.x, body.y + 2 * u, body.w, body.h}, radius, 6 * u,
                  Color{0, 0, 0, 0.45f * (1 - active)});
    canvas.shadow(body, radius, 8 * u, theme::kBlue.fade(0.6f * active));
    canvas.roundRect(body, radius, theme::kSurface);
    canvas.roundRectOutline(body, radius, line, mix(theme::kLineStrong, theme::kBlue, active));

    // Les commandes s'effacent dans la première moitié du repli.
    const float shown = std::max(0.f, 1 - folded * 2.5f);
    if (shown > 0) {
        const auto divider = [&](float y) {
            canvas.roundRect({body.x + line, std::round(y * u), body.w - 2 * line, line}, 0,
                             theme::kLine.fade(shown));
        };
        const auto icon = [&](Button b) {
            const bool pressed = pressed_ == b && !dragging_;
            const Point c = area(b, u).center();
            if (pressed) {
                canvas.roundRect(Rect::around(c, 42 * u, 36 * u), theme::kRadiusMd * u,
                                 theme::kSurface3.fade(shown));
            }
            return (pressed ? theme::kText : theme::kTextDim).fade(shown);
        };

        // Démarrer : le bouton bleu du site. Arrêter : blanc, impossible à confondre.
        divider(kRunTop);
        const Point run = area(Button::Run, u).center();
        const bool pushed = pressed_ == Button::Run && !dragging_;
        canvas.roundRect(
            Rect::around(run, 40 * u, 40 * u), theme::kRadiusLg * u,
            mix(pushed ? theme::kBlueLow : theme::kBlue, theme::kText, active).fade(shown));
        if (state.running) {
            canvas.roundRect(Rect::around(run, 13 * u, 13 * u), 2.5f * u,
                             theme::kBackground.fade(shown));
        } else {
            // Décalé vers la droite : le centre optique d'un triangle n'est pas celui de sa boîte.
            canvas.triangle(run + Point{-3.6f, -5.4f} * u, run + Point{-3.6f, 5.4f} * u,
                            run + Point{5.8f, 0} * u, 1.8f * u, theme::kWhite.fade(shown));
        }

        divider(kSettingsTop);
        const Color gear = icon(Button::Settings);
        const Point wheel = area(Button::Settings, u).center();
        icons::gear(canvas, wheel, 1.08f * u, gear);
        if (badge_.value() > 0) {
            const Point dot = wheel + Point{9.5f, -9.5f} * u;
            canvas.circle(dot, 5 * u * badge_.value(), theme::kSurface.fade(shown));
            canvas.circle(dot, 3.2f * u * badge_.value(), theme::kBlueHigh.fade(shown));
        }
        divider(kHideTop);
        const Color cross = icon(Button::Hide);
        icons::cross(canvas, area(Button::Hide, u).center(), u, cross);
    }

    const Point logoOpen = area(Button::Logo, u).center() + Point{0, u};
    const Point logo = logoOpen + (pill.center() - logoOpen) * folded;
    const float push = pressed_ == Button::Logo && !dragging_ ? 0.9f : 1.f;
    drawLogo(canvas, Rect::around(logo, lerp(26, 21, folded) * u * push,
                                  lerp(28, 23, folded) * u * push));

    if (badge_.value() > 0) {
        // À cheval sur le coin, mais toujours dans la fenêtre.
        const Point corner{body.right() - 5 * u, body.y + 5 * u};
        const float s = u * badge_.value();
        canvas.circle(corner, (kBadge + 2) * s, theme::kSurface);
        canvas.circle(corner, kBadge * s, theme::kBlue);
        icons::arrowDown(canvas, corner, 0.95f * s, theme::kWhite);
    }

    return active_.moving() || folded_.moving() || badge_.moving();
}

void PanelView::touch(const TouchEvent& event, const Metrics& metrics, const UiState& state,
                      Point windowOrigin, float u) {
    const bool compact = state.config.compact;
    switch (event.action) {
        case TouchAction::Down:
            touching_ = true;
            dragging_ = false;
            grabScreen_ = event.screen;
            grabOrigin_ = windowOrigin;
            pressed_ = hit(event.local, u, compact);
            // L'arrêt agit dès l'appui : un geste injecté au même moment pourrait annuler
            // le toucher avant que le doigt se lève.
            if (pressed_ == Button::Run && state.running) {
                pressed_ = Button::None;
                actions_.toggleRunning();
            }
            break;

        case TouchAction::Move: {
            if (!touching_) break;
            const Point delta = event.screen - grabScreen_;
            if (!dragging_ && length(delta) > kDragSlop * metrics.density) dragging_ = true;
            if (dragging_) actions_.movePanel(grabOrigin_ + delta);
            break;
        }

        case TouchAction::Up:
        case TouchAction::Cancel: {
            if (!touching_) break;
            const Button button = pressed_;
            const bool dragged = dragging_;
            touching_ = false;
            dragging_ = false;
            pressed_ = Button::None;
            if (dragged) {
                actions_.dropPanel();
            } else if (event.action == TouchAction::Up && button == hit(event.local, u, compact)) {
                switch (button) {
                    case Button::Logo: actions_.toggleCompact(); break;
                    case Button::Run: actions_.toggleRunning(); break;
                    case Button::Settings: actions_.openMenu(); break;
                    case Button::Hide: actions_.toggleOverlay(); break;
                    case Button::None: break;
                }
            }
            break;
        }
    }
}

}  // namespace helix
