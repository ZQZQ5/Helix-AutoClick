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

class GestureBatch;

// Décide quels curseurs cliquent, et quand. Aucun thread, aucune horloge : le temps est
// toujours passé en paramètre, donc tout se teste sans attendre.
//
// Les doigts simulés sont prévus d'avance, un geste à la fois, et comptés aussitôt ; rollback()
// revient en arrière si le geste est annulé. Les clics directs partent un par un, à leur heure, et
// ne sont comptés qu'à la réponse.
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
    // Des gestes de 150 ms au plus, pour rendre vite l'écran à l'utilisateur. Un appui demandé
    // plus long part seul.
    void setBriefGestures(bool brief) { briefGestures_ = brief; }

    // Quand appeler plan() ensuite. Vide si rien n'est prévu : terminé, ou en attente d'une
    // couleur (setSamples() peut alors débloquer la situation).
    std::optional<Time> nextDue() const;
    // Les appuis du prochain geste, le premier à start == 0. Vide si une condition les bloque.
    std::vector<Stroke> plan(Time now);
    // Le geste s'est interrompu à `cancelledAt` : les appuis finis avant restent comptés, les
    // autres sont à refaire, à partir de `resumeAt`. S'il n'a pas eu lieu du tout, `cancelledAt`
    // est l'instant donné à plan().
    void rollback(Time cancelledAt, Time resumeAt);

    // Quand appeler planDirect() ensuite, qu'un geste soit en cours ou non.
    std::optional<Time> nextDirectDue() const;
    // Les clics directs à demander, au plus un sans réponse par curseur.
    std::vector<DirectClick> planDirect(Time now);
    void answerDirect(int cursorId, DirectResult result, Time now);

    // `capturedAt` : instant où la capture a été demandée.
    void setSamples(const std::vector<ScreenSample>& samples, Time capturedAt);

    // Tous les curseurs ont atteint leur nombre de clics, ou n'ont plus rien à attendre.
    bool finished() const;

private:
    // Le dernier relevé de l'écran pour un curseur.
    struct Reading {
        ScreenSample seen;
        Time at{};
    };
    // Un clic direct demandé ; `beat` permet de le refaire au doigt.
    struct Request {
        Time at;
        Time beat;
        Time deadline;
    };
    struct Progress {
        CursorPlan plan;
        std::optional<Time> due;  // Prochain clic ; vide = attend un autre curseur.
        Time beat{};              // L'heure idéale de ce clic, avant report par schedule().
        Millis delay{0};          // Suiveur : attente tirée pour ce clic, comprise dans `beat`.
        std::int64_t done = 0;  // Par série : depuis que la couleur est là.
        Time lastClickStart = Time::min();  // Time::min() : n'a pas encore cliqué.
        Time lastClickEnd = Time::min();
        std::optional<Reading> reading;
        Time movedAt = Time::min();  // Un relevé plus ancien vise une autre position.
        std::optional<Request> request;
        Time fingerUntil = Time::min();  // Curseur direct sans bouton : au doigt jusque-là.
        // Réglé « avant » un autre : a déjà cliqué pour le prochain clic de celui-ci.
        bool served = false;
        // Le délai demandé par un curseur qui vient de cliquer avant lui. Son rythme n'en est pas
        // décalé : `beat` ne bouge pas.
        Time notBefore = Time::min();
    };
    // Un état par lequel un curseur passe pendant un geste, et quand il devient réel.
    struct Step {
        Time since;
        Progress cursor;
    };
    // Un curseur direct à réveiller quand le geste en cours aura fait cet appui.
    struct Wake {
        Time clickEnd;
        int leader;
        int follower;
    };
    // Une demande d'avant start(), ou d'un curseur retiré : sa réponse ne compte plus.
    struct Stray {
        int cursorId;
        Time deadline;
    };
    struct Turn {
        Progress* cursor;
        Time due;
    };
    struct Pick {
        Progress* cursor;
        Millis start;
        Time due;  // De celui qui l'attend, s'il clique avant un autre.
    };

    // Conditions de clic.
    static bool mayClick(const Progress& cursor, Time at);
    static bool limitReached(const Progress& cursor);
    static bool roundDone(const Progress& cursor);
    static bool screenAllows(const Progress& cursor, Time at);
    static Point spotOf(const Progress& cursor);  // Où cliquer : sous le curseur, ou sur son image.
    static bool usesFinger(const Progress& cursor, Time at);
    // Qui doit cliquer pour que ce curseur, qui a une échéance, avance : lui, ou d'abord un curseur réglé
    // « avant » lui. Celui que sa propre condition arrête ne le retient pas. `from` : au plus tôt.
    Turn turnOf(const Progress& cursor, Time from) const;

    // Échéances.
    static void schedule(Progress& cursor, Time beat);
    void countClick(Progress& cursor, Time start, Time end);
    bool wake(Progress& follower, Time clickEnd);
    // Un curseur vient de cliquer avant `target` : celui-ci attend encore `delay`.
    static void hold(Progress& target, Time clickEnd, Millis delay);
    // Au hasard entre les deux ; `from` si l'attente est fixe.
    Millis draw(Millis from, Millis upTo);

    // Doigts simulés.
    std::optional<Pick> pickNext(const GestureBatch& batch, Time now);
    void place(Progress& cursor, Time start);
    void remember(const Progress& cursor);
    void rewind(Progress& cursor, Time to) const;

    // Clics directs.
    void deliverWakes(Time now);
    void expireRequests(Time now);
    // `beat` : l'heure idéale de ce clic, la sienne ou celle du curseur qui l'attend.
    DirectClick ask(const Turn& turn, Time beat, Time now);
    void settle(Progress& cursor, DirectResult result, Time clickEnd);
    bool awaitsStray(int cursorId) const;
    void disown(const Progress& cursor);

    // Réglages.
    static Progress added(const CursorPlan& plan, Time firstClick);
    void adapt(Progress& cursor, const CursorPlan& plan, bool leaderPresent, Time now);

    Progress* find(int id);
    // Un événement réel vaut pour le curseur, et pour chaque état où une annulation le ramènerait.
    template <class Event>
    void apply(int cursorId, Event event) {
        if (Progress* cursor = find(cursorId)) event(*cursor);
        for (Step& step : history_) {
            if (step.cursor.plan.id == cursorId) event(step.cursor);
        }
    }

    // Android joue un geste un peu après l'heure prévue : un clic direct qui le suit, sans cette
    // marge, partirait avant que le doigt soit levé.
    static constexpr Millis kGestureLag{13};

    const std::size_t maxStrokes_;
    std::minstd_rand random_;
    bool briefGestures_ = false;
    std::vector<Progress> cursors_;
    std::vector<Step> history_;  // Ce que le dernier geste a changé, dans l'ordre.
    std::vector<Wake> wakes_;
    std::vector<Stray> strays_;
    Time lastPlan_ = Time::min();
    Time lastDirect_ = Time::min();
};

}  // namespace helix
