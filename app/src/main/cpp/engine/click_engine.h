#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include "engine/planner.h"

namespace helix {

// Exécute ce que décide le Planner, au bon moment, depuis son propre thread.
// Toutes les méthodes publiques peuvent être appelées depuis n'importe quel thread.
class ClickEngine {
public:
    using Clock = std::chrono::steady_clock;

    // Appelée sur le thread du moteur. Renvoie false si le système refuse le geste.
    // La fin du geste est signalée par onGestureFinished() avec le même identifiant.
    using DispatchFn = std::function<bool(const Gesture& gesture)>;
    // Appelée sur le thread du moteur quand il s'arrête de lui-même : tous les curseurs ont
    // fini, ou le système refuse les gestes.
    using StoppedFn = std::function<void()>;

    ClickEngine(DispatchFn dispatch, StoppedFn onStopped, std::size_t maxStrokes = kMaxStrokes);
    ~ClickEngine();
    ClickEngine(const ClickEngine&) = delete;
    ClickEngine& operator=(const ClickEngine&) = delete;

    void start(ClickPlan plan);
    void stop();
    void update(ClickPlan plan);

    // Suspend les clics tant que l'utilisateur touche Helix : sans cela, le prochain geste
    // injecté annulerait son toucher et il ne pourrait plus arrêter.
    void setHeld(bool held);

    void onGestureFinished(std::uint64_t id, bool completed);
    void setColors(const std::vector<ColorSample>& samples, Clock::time_point capturedAt);

    bool running() const { return running_.load(std::memory_order_acquire); }

private:
    enum class Reply { Pending, Completed, Cancelled };
    using Lock = std::unique_lock<std::mutex>;

    void loop();
    bool waitUntilDue(Lock& lock);
    void send(Lock& lock, const Gesture& gesture, Clock::time_point plannedAt);
    void pauseFor(Millis duration);
    void stopByItself(Lock& lock);

    const DispatchFn dispatch_;
    const StoppedFn onStopped_;

    std::mutex mutex_;
    std::condition_variable wake_;
    std::atomic<bool> running_{false};
    bool quit_ = false;
    bool held_ = false;
    bool changed_ = false;  // Un événement a pu déplacer la prochaine échéance.
    Reply reply_ = Reply::Completed;  // Réponse au dernier geste envoyé.
    Clock::time_point repliedAt_{};
    int refusals_ = 0;                // À la suite.
    std::uint64_t gestureId_ = 0;
    std::uint64_t run_ = 0;  // Change à chaque start() : un geste d'avant ne compte plus.
    Clock::time_point pausedUntil_{};  // Aucun geste avant cet instant.
    Planner planner_;

    std::thread thread_;  // Dernier membre : démarre une fois le reste initialisé.
};

}  // namespace helix
