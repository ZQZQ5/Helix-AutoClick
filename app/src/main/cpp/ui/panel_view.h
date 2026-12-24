#pragma once

#include "ui/animation.h"
#include "ui/view.h"

namespace helix {

// Le panneau flottant : logo, démarrer/arrêter, réglages, masquer.
// Un appui sur le logo le replie en une pastille ; le glisser le déplace.
// Une flèche au coin annonce une nouvelle version, et un point mène à la roue crantée.
class PanelView {
public:
    explicit PanelView(Actions& actions) : actions_(actions) {}

    // Pixels par dp du panneau, réduits si l'écran est trop court pour lui.
    static float unit(Size screen, float density, int size);
    static Size windowSize(float u, bool compact);

    // Vrai une fois l'animation de repli terminée : la fenêtre peut alors rétrécir.
    bool collapsed(const Config& config) const {
        return config.compact && folded_.value() >= 1;
    }

    // Renvoie true tant qu'une animation est en cours.
    bool draw(Canvas& canvas, const Metrics& metrics, const UiState& state, float dt, float u);
    void touch(const TouchEvent& event, const Metrics& metrics, const UiState& state,
               Point windowOrigin, float u);

private:
    enum class Button { None, Logo, Run, Settings, Hide };

    static Rect area(Button button, float u);
    static Button hit(Point p, float u, bool compact);

    Actions& actions_;

    Eased active_{0, 12};  // 0 = prêt, 1 = en train de cliquer.
    Eased folded_{0, 16};  // 0 = ouvert, 1 = pastille.
    Eased badge_{0, 12};   // 1 = une nouvelle version est annoncée.
    bool first_ = true;

    Button pressed_ = Button::None;
    bool touching_ = false;
    bool dragging_ = false;
    Point grabScreen_{};
    Point grabOrigin_{};
};

}  // namespace helix
