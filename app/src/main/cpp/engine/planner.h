#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

#include "engine/click_plan.h"
#include "engine/color_watch.h"
#include "engine/gesture.h"

namespace helix {

// Décide quels curseurs cliquent, et quand. Aucun thread, aucune horloge : le temps est
// toujours passé en paramètre, donc tout se teste sans attendre.
class Planner {
public:
    using Time = std::chrono::steady_clock::time_point;

    // `maxStrokes` : appuis par geste ; les anciens Android en acceptent moins.
    // `seed` : point de départ des attentes au hasard, fixé seulement par les tests.
    explicit Planner(std::size_t maxStrokes = kMaxStrokes,
                     std::uint32_t seed = std::random_device{}())
        : maxStrokes_(maxStrokes), random_(seed) {}

    // Repart de zéro ; les premiers clics sont dus à `firstClick`.
    void start(ClickPlan plan, Time firstClick);
    // Change les réglages en cours de route, en gardant la progression de chaque curseur.
    void update(ClickPlan plan, Time now);

    // Quand appeler plan() ensuite. Vide si rien n'est prévu : terminé, ou en attente d'une
    // couleur (setColors() peut alors débloquer la situation).
    std::optional<Time> nextDue() const;

    // Les appuis du prochain geste, le premier à start == 0. Vide si une condition les bloque.
    // Les compte comme faits ; rollback() revient en arrière si le geste est annulé.
    std::vector<Stroke> plan(Time now);
    // Le geste s'est interrompu à `cancelledAt` : les appuis finis avant restent comptés, les
    // autres sont à refaire, à partir de `resumeAt`. S'il n'a pas eu lieu du tout, `cancelledAt`
    // est l'instant donné à plan().
    void rollback(Time cancelledAt, Time resumeAt);

    // `capturedAt` : instant où la capture a été demandée.
    void setColors(const std::vector<ColorSample>& samples, Time capturedAt);

    // Tous les curseurs ont atteint leur nombre de clics, ou n'ont plus rien à attendre.
    bool finished() const;

private:
    struct Reading {
        std::uint32_t rgb = 0;
        Time at{};
    };
    struct Progress {
        CursorPlan plan;
        std::optional<Time> due;  // Prochain clic ; vide = attend un autre curseur.
        Time beat{};              // L'heure idéale de ce clic, avant report par schedule().
        Millis delay{0};          // Suiveur : attente tirée pour ce clic, comprise dans `beat`.
        std::int64_t done = 0;
        Time lastClickEnd = Time::min();  // Time::min() : n'a pas encore cliqué.
        std::optional<Reading> color;
        Time movedAt = Time::min();  // Un relevé plus ancien vise une autre position.
    };
    // Un état par lequel un curseur passe pendant un geste, et quand il devient réel.
    struct Step {
        Time since;
        Progress cursor;
    };
    struct Pick {
        Progress* cursor;
        Millis start;
    };
    class Batch;

    static bool mayClick(const Progress& cursor, Time at);
    static bool limitReached(const Progress& cursor);
    static bool colorAllows(const Progress& cursor, Time at);

    static void schedule(Progress& cursor, Time beat);
    std::vector<Progress> adapted(const std::vector<Progress>& cursors, const ClickPlan& plan,
                                  Time now);
    void adapt(Progress& cursor, const CursorPlan& plan, bool leaderPresent, Time now);
    // Au hasard entre les deux ; `from` si l'attente est fixe.
    Millis draw(Millis from, Millis upTo);

    std::optional<Pick> pickNext(const Batch& batch, Time now);
    void countClick(Progress& cursor, Time start);
    void wakeFollowers(int leader, Time clickEnd);
    void rewind(Progress& cursor, Time to) const;

    const std::size_t maxStrokes_;
    std::minstd_rand random_;
    std::vector<Progress> cursors_;
    std::vector<Step> history_;  // Le dernier geste, dans l'ordre, pour rollback().
    Time lastPlan_ = Time::min();
};

}  // namespace helix
