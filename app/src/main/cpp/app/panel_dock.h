#pragma once

#include <vector>

#include "core/config.h"
#include "core/geometry.h"
#include "ui/animation.h"

namespace helix {

// Où se trouve le panneau flottant : rangé contre un bord, glissé, et jamais sur un curseur,
// sinon l'autoclick appuierait sur ses propres boutons.
class PanelDock {
public:
    void setScreen(Size screen, Insets cutout);
    void setSize(Size size) { size_ = size; }

    Rect bounds() const;
    bool sliding() const { return x_.moving() || y_.moving(); }
    void step(float dt);

    void drag(Point topLeft);
    // Range la position actuelle dans la configuration : bord le plus proche et hauteur.
    void drop(Config& config) const;
    // Rejoint la place choisie dans `config`, ou la plus proche où il ne couvre aucun curseur.
    // Le choix de l'utilisateur ne change pas : il est retrouvé dès que la place se libère.
    void settle(const Config& config, const std::vector<Point>& cursors, bool animate);
    // Contre le bord droit, en ce moment.
    bool onRight() const;

private:
    Rect travel() const;  // Positions permises pour le coin haut gauche.
    Point rest(bool right, float y) const;
    Point freePlace(bool right, float y, const std::vector<Point>& cursors) const;

    Size screen_{};
    Insets cutout_{};
    Size size_{};
    Eased x_{0, 16};
    Eased y_{0, 16};
};

}  // namespace helix
