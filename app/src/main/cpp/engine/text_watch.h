#pragma once

#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "core/screen_text.h"
#include "engine/click_plan.h"
#include "engine/color_watch.h"

namespace helix {

// Retrouve dans ce qui a été lu à l'écran le texte, ou le nombre, de chaque curseur qui en attend un.
// setPlan() vient du thread principal, le reste du thread de capture.
class TextWatch {
public:
    // `helix` : le panneau. Un endroit dessous n'est pas à cliquer.
    void setPlan(const ClickPlan& plan, Size screen, Rect helix);
    bool active() const;
    // La partie à lire d'une capture de cette taille, en pixels entiers. Lire un seul nombre est bien
    // plus rapide que tout l'écran. Vide : rien à lire, ou une image d'avant une rotation.
    std::optional<Rect> area(Size image) const;
    // `image` : la taille de la capture où ces mots ont été lus.
    std::vector<ScreenSample> sample(const Words& words, Size image) const;

private:
    struct Watched {
        int cursorId;
        std::string text;
        std::optional<Rect> number;  // Où le lire, en pixels ; vide : c'est le texte qui compte.
        bool clicksThere;
    };
    mutable std::mutex mutex_;
    std::vector<Watched> watched_;
    Size screen_{};
    Rect helix_{};
};

// Ce qu'il faut lire autour d'un nombre pour ne pas le couper s'il s'allonge.
Rect roomAround(const Rect& number, Size screen);

}  // namespace helix
