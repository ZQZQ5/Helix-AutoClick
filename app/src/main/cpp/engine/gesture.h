#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <vector>

#include "core/config.h"
#include "core/geometry.h"

namespace helix {

using Millis = std::chrono::milliseconds;

// Un appui dans un geste.
struct Stroke {
    int cursorId = 0;
    Point at;          // En pixels d'écran.
    Millis start{0};   // Depuis le début du geste.
    Millis press{1};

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

// Limites de android.accessibilityservice.GestureDescription. Le nombre de tracés dépend de la
// version : 10 jusqu'à Android 10, 20 ensuite (voir Platform::maxStrokes()).
inline constexpr std::size_t kMaxStrokes = 20;
inline constexpr std::size_t kMaxSimultaneousStrokes = 10;
inline constexpr Millis kMaxGestureLength{kMaxPressMs};

}  // namespace helix
