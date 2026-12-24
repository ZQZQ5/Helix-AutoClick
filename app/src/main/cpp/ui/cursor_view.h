#pragma once

#include "ui/animation.h"
#include "ui/cursor_mark.h"
#include "ui/view.h"

namespace helix {

// Un curseur flottant, ou l'arrivée de son glissement : se déplace au doigt, et ouvre les réglages
// du curseur si on le maintient.
class CursorView {
public:
    enum class Part { Start, SwipeEnd };

    CursorView(int id, Part part, TextEngine& text, Actions& actions)
        : id_(id), part_(part), text_(text), actions_(actions) {}

    // `size` : 0 petit, 1 moyen, 2 grand. Côté impair : le point visé est un pixel entier.
    static Size windowSize(float density, int size);

    // Sens du glissement, pour la flèche de l'arrivée.
    void pointTo(Point direction) { direction_ = direction; }
    void pulse() { pulse_.snap(1), pulse_.to(0); }

    // Renvoie true tant qu'il faut redessiner, y compris pendant un appui maintenu.
    bool draw(Canvas& canvas, const Metrics& metrics, const UiState& state, float dt);
    // `center` : position actuelle du curseur, en pixels d'écran.
    void touch(const TouchEvent& event, const Metrics& metrics, Point center);

private:
    int id_;
    Part part_;
    TextEngine& text_;
    Actions& actions_;

    Point direction_{0, -1};
    Eased active_{0, 12};
    Eased grabbed_{0, 18};
    Eased pulse_{0, 9};

    bool touching_ = false;
    bool dragging_ = false;
    bool opened_ = false;  // Le maintien a déjà ouvert les réglages.
    float heldFor_ = 0;    // En secondes.
    Point grabScreen_{};
    Point grabOffset_{};
};

}  // namespace helix
