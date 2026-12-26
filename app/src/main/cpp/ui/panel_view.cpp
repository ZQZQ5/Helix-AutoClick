#include "ui/panel_view.h"

#include <string>

#include "ui/icons.h"
#include "ui/logo.h"
#include "ui/painter.h"

namespace helix {
namespace {

// Cotes en dp, depuis le coin de la fenêtre.
constexpr float kMargin = 8;  // Place pour l'ombre et le halo.
constexpr float kBodyWidth = 56;
constexpr float kWindowWidth = kBodyWidth + 2 * kMargin;
constexpr float kLogoHeight = 48;
constexpr float kRunHeight = 56;
constexpr float kIconHeight = 46;
constexpr float kHideHeight = 44;

constexpr float kBadge = 7.5f;  // Rayon de la pastille « nouvelle version ».
constexpr float kPill = 36;  // Côté de la pastille du mode mini.

float lerp(float a, float b, float t) { return a + (b - a) * t; }

Rect lerp(Rect a, Rect b, float t) {
    return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.w, b.w, t), lerp(a.h, b.h, t)};
}

}  // namespace

std::vector<PanelView::Slot> PanelView::slots(const Config& config, bool filming) {
    std::vector<Slot> all;
    float top = kMargin;
    const auto add = [&](Button button, float height) {
        all.push_back({button, top, height});
        top += height;
    };
    add(Button::Logo, kLogoHeight);
    if (config.tools.clicker) add(Button::Run, kRunHeight);
    if (config.tools.capture) add(Button::Capture, kIconHeight);
    if (config.tools.recorder) add(Button::Record, kIconHeight);
    // Juste dessous : le bouton d'arrêt ne bouge pas quand celui-ci apparaît.
    if (config.tools.recorder && filming) add(Button::Pause, kIconHeight);
    add(Button::Settings, kIconHeight);
    add(Button::Hide, kHideHeight);
    return all;
}

float PanelView::windowHeight(const Config& config, bool filming) {
    const Slot last = slots(config, filming).back();
    return last.top + last.height + kMargin;
}

float PanelView::unit(Size screen, float density, const Config& config, bool filming) {
    constexpr float kScale[] = {0.82f, 1.f, 1.25f};
    const float shortSideDp = std::min(screen.w, screen.h) / density;
    const float large = shortSideDp >= 600 ? 1.15f : 1.f;  // Tablettes et pliables ouverts.
    return std::min(density * kScale[config.panelSize] * large,
                    screen.h * 0.92f / windowHeight(config, filming));
}

Size PanelView::windowSize(float u, const Config& config, bool filming, bool compact) {
    const float pill = kPill + 2 * kMargin;
    return {std::round((compact ? pill : kWindowWidth) * u),
            std::round((compact ? pill : windowHeight(config, filming)) * u)};
}

Rect PanelView::area(const Slot& slot, float u) {
    return {kMargin * u, slot.top * u, kBodyWidth * u, slot.height * u};
}

PanelView::Button PanelView::hit(Point p, float u, const UiState& state) {
    if (state.config.compact) return Button::Logo;
    for (const Slot& slot : slots(state.config, state.recorder.filming())) {
        if (area(slot, u).contains(p)) return slot.button;
    }
    return Button::None;
}

bool PanelView::draw(Canvas& canvas, const Metrics& metrics, const UiState& state, float dt,
                     float u) {
    active_.to(state.running ? 1.f : 0.f);
    folded_.to(state.config.compact ? 1.f : 0.f);
    badge_.to(state.update && state.update->pending() ? 1.f : 0.f);
    const bool filming = state.recorder.filming();
    filming_.to(filming ? 1.f : 0.f);
    paused_.to(state.recorder.paused() ? 1.f : 0.f);
    if (first_ || !state.animate) {
        active_.snap(active_.target());
        folded_.snap(folded_.target());
        badge_.snap(badge_.target());
        filming_.snap(filming_.target());
        paused_.snap(paused_.target());
        first_ = false;
    } else {
        active_.step(dt);
        folded_.step(dt, 0.01f);
        badge_.step(dt);
        filming_.step(dt);
        paused_.step(dt);
    }
    for (Notice* notice : {&captured_, &recorded_}) notice->left = std::max(0.f, notice->left - dt);
    const float active = active_.value();
    // La fenêtre déjà réduite à la pastille ne contient plus la place du panneau ouvert.
    const bool small = metrics.size.h < windowSize(u, state.config, filming, false).h * 0.8f;
    const float folded = small ? 1.f : folded_.value();

    // La pastille reste contre le bord de l'écran où le panneau est rangé.
    const float pillX =
        !small && state.panelOnRight ? kMargin + kBodyWidth - kPill : kMargin;
    const Rect open{kMargin * u, kMargin * u, kBodyWidth * u,
                    (windowHeight(state.config, filming) - 2 * kMargin) * u};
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
    const std::vector<Slot> all = slots(state.config, filming);
    if (shown > 0) {
        for (const Slot& slot : all) {
            if (slot.button == Button::Logo) continue;
            canvas.roundRect({body.x + line, std::round(slot.top * u), body.w - 2 * line, line}, 0,
                             theme::kLine.fade(shown));
            const Point c = area(slot, u).center();
            const bool pressed = pressed_ == slot.button && !dragging_;
            if (pressed && slot.button != Button::Run) {
                canvas.roundRect(Rect::around(c, 42 * u, 36 * u), theme::kRadiusMd * u,
                                 theme::kSurface3.fade(shown));
            }
            const Color icon = (pressed ? theme::kText : theme::kTextDim).fade(shown);
            switch (slot.button) {
                case Button::Run: drawRun(canvas, c, state.running, u, shown); break;
                case Button::Capture:
                    if (captured_.left > 0) {
                        drawNotice(canvas, c, captured_, u, shown);
                    } else {
                        icons::camera(canvas, c, u, state.canCapture ? icon : icon.fade(0.4f));
                    }
                    break;
                case Button::Record:
                    if (recorded_.left > 0 && state.recorder.idle()) {
                        drawNotice(canvas, c, recorded_, u, shown);
                    } else {
                        drawRecord(canvas, c, state.recorder, u, shown,
                                   state.canRecord ? icon : icon.fade(0.4f));
                    }
                    break;
                case Button::Pause:
                    if (state.recorder.paused()) {
                        canvas.triangle(c + Point{-4.4f, -6.4f} * u, c + Point{-4.4f, 6.4f} * u,
                                        c + Point{6.8f, 0} * u, 1.8f * u, icon);
                    } else {
                        icons::pause(canvas, c, u, icon);
                    }
                    break;
                case Button::Settings: {
                    icons::gear(canvas, c, 1.08f * u, icon);
                    if (badge_.value() <= 0) break;
                    const Point dot = c + Point{9.5f, -9.5f} * u;
                    canvas.circle(dot, 5 * u * badge_.value(), theme::kSurface.fade(shown));
                    canvas.circle(dot, 3.2f * u * badge_.value(), theme::kBlueHigh.fade(shown));
                    break;
                }
                case Button::Hide: icons::cross(canvas, c, u, icon); break;
                case Button::Logo:
                case Button::None: break;
            }
        }
    }

    const Point logoOpen = area(all.front(), u).center() + Point{0, u};
    const Point logo = logoOpen + (pill.center() - logoOpen) * folded;
    const float push = pressed_ == Button::Logo && !dragging_ ? 0.9f : 1.f;
    // Rouge tant qu'on filme, orange en pause : visible aussi quand le panneau est replié.
    drawLogo(canvas,
             Rect::around(logo, lerp(26, 21, folded) * u * push, lerp(28, 23, folded) * u * push),
             mix(theme::kRed, theme::kAmber, paused_.value()), filming_.value());

    if (badge_.value() > 0) {
        // À cheval sur le coin, mais toujours dans la fenêtre.
        const Point corner{body.right() - 5 * u, body.y + 5 * u};
        const float s = u * badge_.value();
        canvas.circle(corner, (kBadge + 2) * s, theme::kSurface);
        canvas.circle(corner, kBadge * s, theme::kBlue);
        icons::arrowDown(canvas, corner, 0.95f * s, theme::kWhite);
    }

    return active_.moving() || folded_.moving() || badge_.moving() || filming_.moving() ||
           paused_.moving() || captured_.left > 0 || recorded_.left > 0;
}

void PanelView::drawRun(Canvas& canvas, Point center, bool running, float u, float shown) const {
    // Démarrer : le bouton bleu du site. Arrêter : blanc, impossible à confondre.
    const bool pushed = pressed_ == Button::Run && !dragging_;
    canvas.roundRect(
        Rect::around(center, 40 * u, 40 * u), theme::kRadiusLg * u,
        mix(pushed ? theme::kBlueLow : theme::kBlue, theme::kText, active_.value()).fade(shown));
    if (running) {
        canvas.roundRect(Rect::around(center, 13 * u, 13 * u), 2.5f * u,
                         theme::kBackground.fade(shown));
    } else {
        // Décalé vers la droite : le centre optique d'un triangle n'est pas celui de sa boîte.
        canvas.triangle(center + Point{-3.6f, -5.4f} * u, center + Point{-3.6f, 5.4f} * u,
                        center + Point{5.8f, 0} * u, 1.8f * u, theme::kWhite.fade(shown));
    }
}

void PanelView::drawRecord(Canvas& canvas, Point center, const RecorderState& recorder, float u,
                           float shown, Color idle) {
    if (!recorder.filming()) {
        // Android demande l'accord, ou le fichier se termine : le bouton attend.
        const float wait = recorder.idle() ? 1.f : 0.4f;
        icons::record(canvas, center, u, idle.fade(wait), theme::kRed.fade(idle.a * wait));
        return;
    }
    canvas.roundRect(Rect::around(center - Point{0, 7 * u}, 13 * u, 13 * u), 3 * u,
                     mix(theme::kRed, theme::kAmber, paused_.value()).fade(shown));
    const std::string time = clockTime(recorder.seconds);
    const TextStyle style = fitted(text_, time, theme::tag(11 * u), (kBodyWidth - 8) * u, 7 * u);
    text_.draw(canvas, time, style, center + Point{0, 14.5f * u},
               mix(theme::kText, theme::kTextDim, paused_.value()).fade(shown), Align::Center);
}

void PanelView::drawNotice(Canvas& canvas, Point center, const Notice& notice, float u,
                           float shown) {
    const float visible = shown * std::min(1.f, notice.left / 0.25f);  // S'efface à la fin.
    if (notice.good) {
        icons::check(canvas, center, u, theme::kBlueHigh.fade(visible));
    } else {
        icons::cross(canvas, center, u, theme::kRed.fade(visible));
    }
}

void PanelView::touch(const TouchEvent& event, const Metrics& metrics, const UiState& state,
                      Point windowOrigin, float u) {
    switch (event.action) {
        case TouchAction::Down:
            touching_ = true;
            dragging_ = false;
            grabScreen_ = event.screen;
            grabOrigin_ = windowOrigin;
            pressed_ = hit(event.local, u, state);
            // L'arrêt agit dès l'appui : un geste injecté au même moment pourrait annuler
            // le toucher avant que le doigt se lève.
            if (pressed_ == Button::Run && state.running) {
                pressed_ = Button::None;
                actions_.toggleRunning();
            } else if (pressed_ == Button::Record && state.recorder.filming()) {
                pressed_ = Button::None;
                actions_.toggleRecording();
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
            } else if (event.action == TouchAction::Up && button == hit(event.local, u, state)) {
                switch (button) {
                    case Button::Logo: actions_.toggleCompact(); break;
                    case Button::Run: actions_.toggleRunning(); break;
                    case Button::Capture: actions_.takeScreenshot(); break;
                    case Button::Record: actions_.toggleRecording(); break;
                    case Button::Pause: actions_.togglePause(); break;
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
