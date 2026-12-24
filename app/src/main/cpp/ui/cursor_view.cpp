#include "ui/cursor_view.h"

#include "ui/theme.h"

namespace helix {
namespace {

// Cotes en dp, dans la fenêtre du curseur.
constexpr float kWindow = 48;  // Le curseur visible est plus petit, cette zone sert à l'attraper.
constexpr float kHoldRadius = 21;

constexpr float kHoldSeconds = 0.45f;
constexpr float kHoldShownAfter = 0.1f;  // Un appui bref ne fait pas clignoter l'anneau.

void drawPulse(Canvas& canvas, Point center, float u, float strength) {
    if (strength <= 0) return;
    // Part du bord de l'anneau vers l'extérieur : le centre reste libre pour lire l'écran.
    canvas.ring(center, (10 + 9 * (1 - strength)) * u, 1.5f * u,
                theme::kBlueHigh.fade(0.85f * strength));
}

void drawHold(Canvas& canvas, Point center, float u, float heldFor) {
    const float progress = (heldFor - kHoldShownAfter) / (kHoldSeconds - kHoldShownAfter);
    if (progress <= 0) return;
    constexpr float kTurn = 6.2831853f;
    canvas.ring(center, kHoldRadius * u, 3.6f * u, theme::kBackground.fade(0.55f));
    canvas.arc(center, kHoldRadius * u, 2 * u, -kTurn / 4, kTurn * std::min(progress, 1.f),
               theme::kBlueHigh);
}

}  // namespace

Size CursorView::windowSize(float density, int size) {
    constexpr float kScale[] = {0.75f, 1.f, 1.5f};
    // Impair : le point visé tombe au centre exact d'un pixel.
    const float side = 2 * std::floor(kWindow * density * kScale[size] / 2) + 1;
    return {side, side};
}

bool CursorView::draw(Canvas& canvas, const Metrics& metrics, const UiState& state, float dt) {
    canvas.clear({0, 0, 0, 0});
    const Cursor* cursor = state.config.find(id_);
    if (cursor == nullptr) return false;

    const bool holding = touching_ && !dragging_ && !opened_;
    if (holding) heldFor_ += dt;

    active_.to(state.running ? 1.f : 0.f);
    grabbed_.to(touching_ && !opened_ ? 1.f : 0.f);
    if (state.animate) {
        active_.step(dt);
        grabbed_.step(dt);
        pulse_.step(dt, 0.02f);
    } else {
        active_.snap(active_.target());
        grabbed_.snap(grabbed_.target());
        pulse_.snap(0);
    }

    const float u = metrics.size.w / kWindow;
    const Point center{metrics.size.w / 2, metrics.size.h / 2};
    CursorMark mark = markOf(*cursor, state.config);
    // Le style d'origine passe au bleu en marche ; une couleur choisie ne change jamais.
    if (cursor->tint == 0) mark.ring = mix(mark.ring, theme::kBlueHigh, active_.value());

    drawPulse(canvas, center, u, pulse_.value());
    if (holding && state.animate) drawHold(canvas, center, u, heldFor_);
    if (part_ == Part::Start) {
        drawCursorMark(canvas, text_, center, u, mark, active_.value(), grabbed_.value());
    } else {
        drawSwipeEnd(canvas, text_, center, u, mark, direction_, active_.value(), grabbed_.value());
    }

    // En dernier : ouvrir les réglages peut modifier tout ce que `state` désigne.
    if (holding && heldFor_ >= kHoldSeconds) {
        opened_ = true;
        actions_.openCursorMenu(id_);
        return true;
    }
    return holding || active_.moving() || grabbed_.moving() || pulse_.moving();
}

void CursorView::touch(const TouchEvent& event, const Metrics& metrics, Point center) {
    switch (event.action) {
        case TouchAction::Down:
            touching_ = true;
            dragging_ = false;
            opened_ = false;
            heldFor_ = 0;
            grabScreen_ = event.screen;
            grabOffset_ = center - event.screen;
            break;

        case TouchAction::Move:
            if (!touching_ || opened_) break;
            if (length(event.screen - grabScreen_) > kDragSlop * metrics.density) dragging_ = true;
            if (!dragging_) break;
            if (part_ == Part::Start) {
                actions_.moveCursor(id_, event.screen + grabOffset_);
            } else {
                actions_.moveSwipeEnd(id_, event.screen + grabOffset_);
            }
            break;

        case TouchAction::Up:
        case TouchAction::Cancel:
            if (dragging_) actions_.dropCursor(id_);
            touching_ = false;
            dragging_ = false;
            break;
    }
}

}  // namespace helix
