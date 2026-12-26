#pragma once

#include <optional>
#include <string>

#include "ui/view.h"

namespace helix {

// La barre posée sur un écran figé : deux lignes d'explication, « Annuler » et « Valider ». Elle couvre
// une partie de l'écran, et un bouton de jeu est souvent en bas : une flèche la passe de l'autre côté.
struct PickBar {
    enum class Button { None, Cancel, Confirm, Move };

    float u = 1;
    Rect bar;
    Rect cancel;
    Rect confirm;
    Rect move;
    bool onTop = false;

    // `onTop` : le côté voulu. `chosen` : ce qui est déjà choisi, que la barre évite de couvrir.
    static PickBar layout(const Metrics& metrics, bool onTop, const std::optional<Rect>& chosen);

    // `ready` : il y a quelque chose à valider.
    Button hit(Point p, bool ready) const;
    void draw(Canvas& canvas, TextEngine& text, const Strings& strings, const std::string& title,
              const std::string& hint, bool ready, Button pressed) const;
};

}  // namespace helix
