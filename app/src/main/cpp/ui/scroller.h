#pragma once

#include "gfx/canvas.h"
#include "ui/animation.h"

namespace helix {

// Défilement vertical au doigt : suivi, élan, bornes, et les repères dessinés sur les bords.
class Scroller {
public:
    float offset() const { return std::round(position_.value()); }  // En pixels entiers.
    // `max` : ce qui dépasse de la vue. Ramène la position dans les bornes.
    void limit(float max);

    // Un doigt se pose. Vrai s'il arrête un élan : il ne doit alors rien toucher d'autre.
    bool hold();
    void grab(float y);  // Il se met à glisser ; le contenu part d'où il est, sans sauter.
    void drag(float y);
    void release(bool glide);

    // Avance l'élan ; vrai tant qu'il faut redessiner.
    bool step(float dt, bool animate);

    // Un fondu en bas et une réglette à droite disent qu'il y a autre chose à voir.
    void drawEdges(Canvas& view, float u) const;

private:
    static constexpr float kGlide = 6;  // Freinage après le lever du doigt.

    Eased position_{0, kGlide};
    float max_ = 0;
    bool dragging_ = false;
    float grabbedY_ = 0;
    float grabbedAt_ = 0;
    float last_ = 0;
    float velocity_ = 0;  // En pixels par seconde.
};

}  // namespace helix
