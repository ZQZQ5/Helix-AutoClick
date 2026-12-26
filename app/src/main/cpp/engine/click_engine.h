#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include "engine/planner.h"
#include "engine/scenario_runner.h"

namespace helix {

// Exécute ce que décide le Planner, au bon moment, depuis son propre thread.
// Toutes les méthodes publiques peuvent être appelées depuis n'importe quel thread.
class ClickEngine {
public:
    using Clock = std::chrono::steady_clock;

    // Appelée sur le thread du moteur. Renvoie false si le système refuse le geste.
    // La fin du geste est signalée par onGestureFinished() avec le même identifiant.
    using DispatchFn = std::function<bool(const Gesture& gesture)>;
    // Appelée sur le thread du moteur, une fois par clic direct ; ne doit pas bloquer. La réponse
    // arrive par onDirectFinished().
    using DirectFn = std::function<void(const DirectClick& click)>;
    // Appelée sur le thread du moteur quand il s'arrête de lui-même : tous les curseurs ont
    // fini, ou le système refuse les gestes.
    using StoppedFn = std::function<void()>;
    // Appelée sur le thread du moteur : une action de scénario qui n'est pas un clic. Ne doit pas bloquer.
    using DeedFn = std::function<void(StepKind kind, int scenario)>;

    ClickEngine(DispatchFn dispatch, DirectFn direct, StoppedFn onStopped,
                std::size_t maxStrokes = kMaxStrokes, DeedFn deed = {});
    ~ClickEngine();
    ClickEngine(const ClickEngine&) = delete;
    ClickEngine& operator=(const ClickEngine&) = delete;

    void start(ClickPlan plan, ScenarioPlans scenarios = {});
    void stop();
    void update(ClickPlan plan, ScenarioPlans scenarios = {});

    // Suspend les clics tant que l'utilisateur touche Helix : sans cela, le prochain geste
    // injecté annulerait son toucher et il ne pourrait plus arrêter.
    void setHeld(bool held);

    // Suspendre les doigts simulés pendant ce temps après chaque toucher de l'utilisateur ; 0 =
    // jamais. Les clics directs ne le gênent pas et continuent.
    void setTouchPause(Millis resumeAfter);
    // L'utilisateur vient de poser un doigt, n'importe où sur l'écran.
    void onUserTouch();

    void onGestureFinished(std::uint64_t id, bool completed);
    void onDirectFinished(int cursorId, DirectResult result);
    void setSamples(const std::vector<ScreenSample>& samples, Clock::time_point capturedAt);

    bool running() const { return running_.load(std::memory_order_acquire); }

private:
    enum class Reply { Pending, Completed, Cancelled };
    using Lock = std::unique_lock<std::mutex>;

    // Le geste en cours. Oublié par start() et stop() : il n'est alors plus celui du plan.
    struct Flight {
        std::uint64_t id;
        Clock::time_point plannedAt;
        Clock::time_point deadline;  // Sans réponse après cette heure, le geste est à refaire.
        bool scenario;               // Demandé par un scénario, pas par le Planner.
    };

    void loop();
    bool act(Lock& lock);
    void settleGesture();
    bool playScenario(Lock& lock);
    bool sendDirect(Lock& lock);
    bool sendGesture(Lock& lock);
    // `plannedAt` : l'instant où ces appuis ont été décidés.
    void fly(Lock& lock, std::vector<Stroke> strokes, Clock::time_point plannedAt, bool scenario);
    void giveBack(bool scenario, Clock::time_point cancelledAt, Clock::time_point resumeAt);
    void stopByItself(Lock& lock);
    Clock::time_point nextEvent() const;
    Clock::time_point fingersFrom() const;

    // Applique `change` sous le verrou, puis réveille la boucle.
    template <class Change>
    void signal(Change change);

    const DispatchFn dispatch_;
    const DirectFn direct_;
    const StoppedFn onStopped_;
    const DeedFn deed_;

    std::mutex mutex_;
    std::condition_variable wake_;
    std::atomic<bool> running_{false};
    bool quit_ = false;
    bool held_ = false;
    bool changed_ = false;  // Quelque chose est à réexaminer.

    std::optional<Flight> flight_;
    Reply reply_ = Reply::Pending;  // Réponse au geste en cours.
    Clock::time_point repliedAt_{};
    std::uint64_t gestureId_ = 0;
    int refusals_ = 0;  // À la suite.

    Millis touchPause_{0};
    Clock::time_point pausedUntil_{};         // Aucun clic avant cet instant.
    Clock::time_point fingersPausedUntil_{};  // Aucun doigt simulé avant cet instant.
    Clock::time_point touchedUntil_{};        // Pareil, mais à cause d'un toucher : révocable.
    Planner planner_;
    ScenarioRunner scenarios_;

    std::thread thread_;  // Dernier membre : démarre une fois le reste initialisé.
};

}  // namespace helix
