#pragma once

#include <optional>
#include <vector>

#include "core/config.h"
#include "engine/gesture.h"

namespace helix {

// Ce que le moteur doit savoir d'un curseur, une fois la configuration appliquée à l'écran.
struct CursorPlan {
    int id = 0;
    Point at;  // En pixels d'écran.
    Millis interval{100};
    Millis intervalUpTo{0};  // Au-dessus de `interval` : tiré au hasard entre les deux.
    Millis press{0};         // 0 = automatique.
    std::int64_t limit = 0;  // 0 = sans fin.
    int after = 0;           // Identifiant du curseur suivi ; 0 = à son rythme.
    Millis afterDelay{0};
    Millis afterDelayUpTo{0};
    ScreenCondition watch{};
    ClickMethod method = ClickMethod::Finger;
    std::optional<Swipe> swipe{};  // Un glissement, qui dure `press` en tout.

    // `limit` se compte par série : à la fin de chacune, l'écran dit s'il faut recommencer.
    bool inRounds() const { return limit > 0 && watch.active() && watch.again; }
};

using ClickPlan = std::vector<CursorPlan>;

// Position en pixels, toujours à l'intérieur de l'écran.
Point onScreen(const Cursor& cursor, Size screen);
Point swipeEnd(const Cursor& cursor, Size screen);

// Un curseur désactivé n'y figure pas.
ClickPlan makePlan(const Config& config, Size screen);

}  // namespace helix
