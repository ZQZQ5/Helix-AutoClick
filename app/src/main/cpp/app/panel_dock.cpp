#include "app/panel_dock.h"

namespace helix {

void PanelDock::setScreen(Size screen, Insets cutout) {
    screen_ = screen;
    cutout_ = cutout;
}

Rect PanelDock::bounds() const {
    return {std::round(x_.value()), std::round(y_.value()), size_.w, size_.h};
}

void PanelDock::step(float dt) {
    // Au demi-pixel près : au-delà, on ne verrait plus la différence.
    x_.step(dt, 0.5f);
    y_.step(dt, 0.5f);
}

Rect PanelDock::travel() const {
    const float right = screen_.w - cutout_.right - size_.w;
    const float bottom = screen_.h - cutout_.bottom - size_.h;
    return {cutout_.left, cutout_.top, std::max(0.f, right - cutout_.left),
            std::max(0.f, bottom - cutout_.top)};
}

Point PanelDock::rest(bool right, float y) const {
    const Rect area = travel();
    return {right ? area.right() : area.x, clampSafe(y, area.y, area.bottom())};
}

void PanelDock::drag(Point topLeft) {
    const Rect area = travel();
    x_.snap(clampSafe(topLeft.x, area.x, area.right()));
    y_.snap(clampSafe(topLeft.y, area.y, area.bottom()));
}

void PanelDock::drop(Config& config) const {
    config.panelOnRight = x_.value() > travel().center().x;
    // La hauteur est celle du haut : la pastille et le panneau ouvert partagent leur logo.
    if (screen_.h > 0) config.panelY = clampSafe(y_.value() / screen_.h, 0, 1);
}

bool PanelDock::onRight() const { return x_.target() > travel().center().x; }

void PanelDock::settle(const Config& config, const std::vector<Point>& cursors, bool animate) {
    if (screen_.h <= 0) return;
    const Point place = freePlace(config.panelOnRight, config.panelY * screen_.h, cursors);
    if (animate) {
        x_.to(place.x);
        y_.to(place.y);
    } else {
        x_.snap(place.x);
        y_.snap(place.y);
    }
}

Point PanelDock::freePlace(bool right, float y, const std::vector<Point>& cursors) const {
    const auto free = [&](Point at) {
        const Rect panel{at.x, at.y, size_.w, size_.h};
        return std::none_of(cursors.begin(), cursors.end(),
                            [&](Point cursor) { return panel.contains(cursor); });
    };
    if (free(rest(right, y))) return rest(right, y);
    // De proche en proche en s'éloignant de la hauteur voulue, l'autre bord d'abord.
    const float step = std::max(1.f, size_.h / 6);
    for (float away = 0; away <= screen_.h; away += step) {
        for (const float offset : {away, -away}) {
            for (const bool side : {!right, right}) {
                if (const Point place = rest(side, y + offset); free(place)) return place;
            }
        }
    }
    // Aucune place : App retire du plan les curseurs restés dessous.
    return rest(right, y);
}

}  // namespace helix
