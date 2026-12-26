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
    // Identifiant du curseur après, ou avant, lequel il clique. Les deux à 0 : à son rythme.
    int after = 0;
    int before = 0;
    Millis linkDelay{0};
    Millis linkDelayUpTo{0};
    ScreenCondition watch{};
    ClickMethod method = ClickMethod::Finger;
    std::optional<Swipe> swipe{};  // Un glissement, qui dure `press` en tout.
    // Pour une condition de scénario : personne ne cliquera dessus. Elle peut être sous le panneau.
    bool onlyLooks = false;

    // `limit` se compte par série : à la fin de chacune, l'écran dit s'il faut recommencer.
    bool inRounds() const { return limit > 0 && watch.active() && watch.again; }

    friend bool operator==(const CursorPlan&, const CursorPlan&) = default;
};

// La durée d'un appui, une fois choisie si elle est automatique.
Millis pressOf(const CursorPlan& plan);

using ClickPlan = std::vector<CursorPlan>;

// Position en pixels, toujours à l'intérieur de l'écran.
Point onScreen(const Cursor& cursor, Size screen);
Point swipeEnd(const Cursor& cursor, Size screen);

// Les curseurs qui cliquent d'eux-mêmes, ou d'après un autre. Un curseur désactivé n'y figure pas.
ClickPlan makePlan(const Config& config, Size screen);

struct StepPlan {
    StepKind kind = StepKind::Wait;
    CursorPlan cursor{};     // Pour Cursor.
    std::int64_t times = 1;
    Millis wait{0};          // Voir Step::wait.

    friend bool operator==(const StepPlan&, const StepPlan&) = default;
};

struct ScenarioPlan {
    int id = 0;
    ClickPlan conditions;  // Chacune regarde l'écran comme le ferait un curseur : voir conditionId().
    MatchKind match = MatchKind::All;
    std::vector<StepPlan> steps;
    bool eachTime = false;
    Millis rest{0};
    std::int64_t limit = 0;

    friend bool operator==(const ScenarioPlan&, const ScenarioPlan&) = default;
};
using ScenarioPlans = std::vector<ScenarioPlan>;

// Le numéro sous lequel l'écran est regardé pour cette condition. Négatif : jamais celui d'un curseur.
int conditionId(int scenario, int index);

// Un scénario désactivé ou sans action n'y figure pas. Une action dont le curseur est désactivé est sautée.
ScenarioPlans makeScenarios(const Config& config, Size screen);

// Ses conditions seules, prêtes à être regardées.
ClickPlan looksOf(const Scenario& scenario, Size screen);
bool readsText(const ClickPlan& plan);

// Tout ce qui se regarde à l'écran, pour un curseur ou un scénario.
ClickPlan watchedBy(const ClickPlan& plan, const ScenarioPlans& scenarios);

}  // namespace helix
