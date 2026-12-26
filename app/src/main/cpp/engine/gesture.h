#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/config.h"
#include "core/geometry.h"

namespace helix {

using Millis = std::chrono::milliseconds;

// Ce qu'un glissement ajoute à un appui. Les deux attentes sont comprises dans sa durée.
struct Swipe {
    Point to;
    Millis holdStart{0};  // Doigt posé, avant de partir.
    Millis holdEnd{0};    // Arrivé, avant de se lever.

    friend bool operator==(const Swipe&, const Swipe&) = default;
};

// Un appui ou un glissement dans un geste.
struct Stroke {
    int cursorId = 0;
    Point at;          // En pixels d'écran.
    Millis start{0};   // Depuis le début du geste.
    Millis press{1};
    std::optional<Swipe> swipe{};  // Vide = appui sur place. Voir strokePath().

    Millis end() const { return start + press; }
};

// Android n'exécute qu'un geste à la fois : en envoyer un second annule le premier. Tous les
// curseurs partagent donc un même geste, qui peut toucher plusieurs applis en écran scindé.
struct Gesture {
    std::uint64_t id = 0;
    std::vector<Stroke> strokes;  // Triés par début.

    Millis length() const {
        Millis end{0};
        for (const Stroke& s : strokes) end = std::max(end, s.end());
        return end;
    }
};

// Un clic demandé directement au bouton de l'appli, sans doigt simulé : il ne partage rien avec
// les gestes, et part donc en même temps qu'eux.
struct DirectClick {
    int cursorId = 0;
    Point at;         // En pixels d'écran.
    Millis delay{0};  // À attendre avant de cliquer, pour respecter la cadence prévue.
};

enum class DirectResult {
    Clicked = 0,       // Le bouton a accepté. Rien ne garantit que l'appli en a fait quelque chose.
    NothingThere = 1,  // Aucun bouton à cet endroit, ou il refuse : passer au doigt simulé.
    NoAnswer = 2,      // L'appli n'a pas répondu à temps ; le clic peut encore avoir lieu, donc ne
                       // surtout pas le refaire au doigt.
};

// Limites de android.accessibilityservice.GestureDescription. Le nombre de tracés dépend de la
// version : 10 jusqu'à Android 10, 20 ensuite (voir Platform::maxStrokes()).
inline constexpr std::size_t kMaxStrokes = 20;
inline constexpr std::size_t kMaxSimultaneousStrokes = 10;
inline constexpr Millis kMaxGestureLength{kMaxPressMs};

}  // namespace helix
