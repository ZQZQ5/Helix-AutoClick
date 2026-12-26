#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <vector>

#include "engine/click_plan.h"
#include "engine/color_watch.h"
#include "engine/gesture.h"

namespace helix {

// Joue les scénarios : regarde l'écran, choisit le premier dont les conditions sont remplies, puis
// enchaîne ses actions, une seule à la fois. Comme le Planner, ni thread ni horloge : le temps est
// toujours passé en paramètre.
//
// Les curseurs d'un scénario ne sont pas dans le Planner. Les deux partagent l'écran : ClickEngine donne
// la main à celui-ci d'abord, puis au Planner entre deux actions.
class ScenarioRunner {
public:
    using Time = std::chrono::steady_clock::time_point;

    explicit ScenarioRunner(std::uint32_t seed = std::random_device{}()) : random_(seed) {}

    // Repart de zéro ; rien ne se joue avant `first`.
    void start(ScenarioPlans plans, Time first);
    // Change les réglages en cours de route. Un scénario modifié pendant qu'il joue s'arrête là.
    void update(ScenarioPlans plans, Time now);
    // `capturedAt` : instant où la capture a été demandée.
    void setSamples(const std::vector<ScreenSample>& samples, Time capturedAt);

    // Une action : un doigt simulé, un clic direct, ou autre chose.
    struct Move {
        int scenario = 0;
        StepKind kind = StepKind::Wait;
        std::optional<Stroke> stroke{};
        std::optional<DirectClick> click{};
    };
    // Ce qu'il faut faire maintenant ; à rappeler tant qu'elle répond. `fingers` : un doigt simulé peut
    // partir. Un doigt attend ensuite strokeDone() ou strokeCancelled() ; un clic direct, answerDirect().
    std::optional<Move> next(Time now, bool fingers);
    // Quand rappeler next(), après son dernier appel. Vide : rien à faire avant une réponse ou un relevé.
    struct Due {
        Time at;
        bool finger;  // Inutile avant qu'un doigt simulé puisse partir.
    };
    std::optional<Due> nextDue() const { return due_; }

    void strokeDone(Time end);
    void strokeCancelled(Time resumeAt);
    bool awaitsDirect(int cursorId) const { return asked_ && asked_->cursor == cursorId; }
    void answerDirect(DirectResult result, Time now);

    bool playing() const { return playing_ != 0; }
    // Plus aucun scénario ne jouera jamais.
    bool finished() const;

private:
    enum class Truth { No, Yes, Unknown };

    struct Reading {
        ScreenSample seen;
        Time at;
    };
    // Ce qui reste d'un scénario d'une fois sur l'autre.
    struct Life {
        std::int64_t runs = 0;
        bool armed = true;  // Faux : a joué, et ses conditions n'ont pas cessé d'être remplies.
    };
    struct Asked {
        int cursor;
        Time deadline;
    };

    const ScenarioPlan* find(int id) const;
    bool exhausted(const ScenarioPlan& plan) const;
    // `since` : les images d'avant ne comptent pas. Sans `guess`, une condition restée longtemps sans
    // image reste inconnue ; avec, elle finit par compter comme non remplie.
    Truth look(const CursorPlan& wanted, Time since, Time now, bool guess);
    Truth look(const ScenarioPlan& plan, Time since, Time now, bool guess);
    // Ceux dont les conditions ont cessé d'être remplies peuvent rejouer.
    void rearm(Time now);

    const ScenarioPlan* choose(Time now);
    void begin(const ScenarioPlan& plan, Time now);
    void end(const ScenarioPlan& plan, Time now, bool complete);
    std::optional<Move> play(const ScenarioPlan& plan, Time now, bool fingers);
    std::optional<Move> clickCursor(const ScenarioPlan& plan, const StepPlan& step, Time now, bool fingers);
    void clicked(Time end);
    void nextStep(Time from);
    void callBack(Time at, bool finger = false);
    Millis draw(Millis from, Millis upTo);

    std::minstd_rand random_;
    ScenarioPlans plans_;
    std::map<int, Reading> readings_;   // Par numéro de condition ou de curseur.
    std::map<int, Time> validFrom_;     // Un relevé plus ancien visait autre chose.
    std::map<int, Life> lives_;         // Par scénario.
    std::optional<Due> due_;

    Time lookFrom_{};  // Les images d'avant montrent encore l'effet du scénario précédent.
    int playing_ = 0;
    std::size_t step_ = 0;
    std::int64_t clicks_ = 0;  // Déjà faits pour cette action.
    Time stepSince_{};
    Time notBefore_{};         // La prochaine chose à faire n'a pas lieu avant.
    Time lastClickEnd_ = Time::min();
    ScreenSample target_{};
    bool flying_ = false;      // Un doigt simulé est parti.
    std::optional<Asked> asked_;
    Time fingerUntil_ = Time::min();  // Aucun bouton à activer en direct : au doigt jusque-là.
};

}  // namespace helix
