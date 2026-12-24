#include "engine/click_engine.h"

#include <algorithm>
#include <utility>

namespace helix {
namespace {

using namespace std::chrono_literals;

// Laisse le doigt quitter « Démarrer » et les curseurs devenir transparents au toucher.
constexpr auto kStartDelay = 250ms;
constexpr auto kResumeDelay = 150ms;
// Un geste annulé signifie que l'utilisateur touche l'écran : on lui laisse la main.
constexpr auto kUserTouchPause = 400ms;
constexpr auto kReplyTimeout = 1000ms;  // En plus de la durée du geste.
constexpr auto kRefusalRetry = 100ms;
constexpr int kMaxRefusals = 10;
// Une attente de plusieurs heures est découpée : certaines horloges système débordent sinon.
constexpr auto kMaxWait = 1h;

}  // namespace

ClickEngine::ClickEngine(DispatchFn dispatch, StoppedFn onStopped, std::size_t maxStrokes)
    : dispatch_(std::move(dispatch)),
      onStopped_(std::move(onStopped)),
      planner_(maxStrokes),
      thread_([this] { loop(); }) {}

ClickEngine::~ClickEngine() {
    {
        std::lock_guard lock(mutex_);
        quit_ = true;
        running_ = false;
    }
    wake_.notify_all();
    thread_.join();
}

void ClickEngine::start(ClickPlan plan) {
    {
        std::lock_guard lock(mutex_);
        pauseFor(kStartDelay);
        planner_.start(std::move(plan), pausedUntil_);
        refusals_ = 0;
        ++run_;
        changed_ = true;
        running_ = true;
    }
    wake_.notify_all();
}

void ClickEngine::stop() {
    {
        std::lock_guard lock(mutex_);
        running_ = false;
    }
    wake_.notify_all();
}

void ClickEngine::update(ClickPlan plan) {
    {
        std::lock_guard lock(mutex_);
        planner_.update(std::move(plan), Clock::now());
        changed_ = true;
    }
    wake_.notify_all();
}

void ClickEngine::setHeld(bool held) {
    {
        std::lock_guard lock(mutex_);
        if (held_ && !held) pauseFor(kResumeDelay);
        held_ = held;
        changed_ = true;
    }
    wake_.notify_all();
}

void ClickEngine::onGestureFinished(std::uint64_t id, bool completed) {
    {
        std::lock_guard lock(mutex_);
        if (id != gestureId_) return;  // Réponse tardive d'un geste abandonné.
        reply_ = completed ? Reply::Completed : Reply::Cancelled;
        repliedAt_ = Clock::now();
    }
    wake_.notify_all();
}

void ClickEngine::setColors(const std::vector<ColorSample>& samples,
                            Clock::time_point capturedAt) {
    {
        std::lock_guard lock(mutex_);
        planner_.setColors(samples, capturedAt);
        changed_ = true;
    }
    wake_.notify_all();
}

void ClickEngine::loop() {
    Lock lock(mutex_);
    for (;;) {
        wake_.wait(lock, [this] { return quit_ || (running_ && !held_); });
        if (quit_) return;
        if (planner_.finished()) {
            stopByItself(lock);
            continue;
        }
        if (!waitUntilDue(lock)) continue;

        const auto now = Clock::now();
        Gesture gesture;
        gesture.strokes = planner_.plan(now);
        if (gesture.strokes.empty()) continue;  // nextDue() est alors vide ou plus tard.
        gesture.id = ++gestureId_;
        send(lock, gesture, now);
    }
}

// Renvoie false si l'attente a été écourtée : tout est alors à réexaminer.
bool ClickEngine::waitUntilDue(Lock& lock) {
    changed_ = false;
    const auto horizon = Clock::now() + kMaxWait;
    const auto due = planner_.nextDue();
    const auto target = due ? std::max(*due, pausedUntil_) : horizon;
    const bool interrupted = wake_.wait_until(lock, std::min(target, horizon), [this] {
        return quit_ || !running_ || held_ || changed_;
    });
    return !interrupted && due && target <= horizon;
}

void ClickEngine::send(Lock& lock, const Gesture& gesture, Clock::time_point plannedAt) {
    const auto run = run_;
    // Après un arrêt ou un redémarrage, ce geste n'est plus celui du plan en cours.
    const auto abandoned = [&] { return !running_ || run != run_; };
    reply_ = Reply::Pending;

    lock.unlock();
    const bool accepted = dispatch_(gesture);
    lock.lock();
    if (abandoned()) return;

    if (!accepted) {
        pauseFor(kRefusalRetry);
        planner_.rollback(plannedAt, pausedUntil_);
        if (++refusals_ >= kMaxRefusals) stopByItself(lock);
        return;
    }
    refusals_ = 0;

    // Envoyer un autre geste avant la réponse annulerait celui-ci.
    wake_.wait_for(lock, gesture.length() + kReplyTimeout,
                   [&] { return abandoned() || reply_ != Reply::Pending; });
    if (abandoned() || reply_ == Reply::Completed) return;
    if (reply_ == Reply::Cancelled) {
        pauseFor(kUserTouchPause);
        planner_.rollback(repliedAt_, pausedUntil_);
    } else {
        // Sans réponse, rien ne dit que le geste ait commencé.
        planner_.rollback(plannedAt, std::max(pausedUntil_, Clock::now()));
    }
}

// Vaut pour tous les clics, même ceux qu'un changement de réglage avancerait entre-temps.
void ClickEngine::pauseFor(Millis duration) {
    pausedUntil_ = std::max(pausedUntil_, Clock::now() + duration);
}

void ClickEngine::stopByItself(Lock& lock) {
    running_ = false;
    lock.unlock();
    onStopped_();
    lock.lock();
}

}  // namespace helix
