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

ClickEngine::ClickEngine(DispatchFn dispatch, DirectFn direct, StoppedFn onStopped,
                         std::size_t maxStrokes, DeedFn deed)
    : dispatch_(std::move(dispatch)),
      direct_(std::move(direct)),
      onStopped_(std::move(onStopped)),
      deed_(std::move(deed)),
      planner_(maxStrokes),
      thread_([this] { loop(); }) {}

ClickEngine::~ClickEngine() {
    signal([this] {
        quit_ = true;
        running_ = false;
        flight_.reset();
    });
    thread_.join();
}

template <class Change>
void ClickEngine::signal(Change change) {
    {
        std::lock_guard lock(mutex_);
        change();
        changed_ = true;
    }
    wake_.notify_all();
}

// ---- Demandes et réponses, depuis n'importe quel thread ----

void ClickEngine::start(ClickPlan plan, ScenarioPlans scenarios) {
    signal([&] {
        pausedUntil_ = std::max(pausedUntil_, Clock::now() + kStartDelay);
        touchedUntil_ = {};  // Toucher « Démarrer » n'est pas toucher l'appli visée.
        planner_.start(std::move(plan), pausedUntil_);
        scenarios_.start(std::move(scenarios), pausedUntil_);
        flight_.reset();
        refusals_ = 0;
        running_ = true;
    });
}

void ClickEngine::stop() {
    signal([this] {
        running_ = false;
        flight_.reset();
    });
}

void ClickEngine::update(ClickPlan plan, ScenarioPlans scenarios) {
    signal([&] {
        const auto now = Clock::now();
        planner_.update(std::move(plan), now);
        scenarios_.update(std::move(scenarios), now);
    });
}

void ClickEngine::setHeld(bool held) {
    signal([&] {
        if (held_ && !held) {
            pausedUntil_ = std::max(pausedUntil_, Clock::now() + kResumeDelay);
        }
        held_ = held;
    });
}

void ClickEngine::setTouchPause(Millis resumeAfter) {
    signal([&] {
        if (resumeAfter < touchPause_) touchedUntil_ = {};
        touchPause_ = resumeAfter;
        planner_.setBriefGestures(resumeAfter > 0ms);
    });
}

void ClickEngine::onUserTouch() {
    signal([this] {
        if (touchPause_ > 0ms) touchedUntil_ = Clock::now() + touchPause_;
    });
}

void ClickEngine::onGestureFinished(std::uint64_t id, bool completed) {
    signal([&] {
        if (!flight_ || id != flight_->id) return;  // Réponse tardive d'un geste abandonné.
        reply_ = completed ? Reply::Completed : Reply::Cancelled;
        repliedAt_ = Clock::now();
    });
}

void ClickEngine::onDirectFinished(int cursorId, DirectResult result) {
    signal([&] {
        if (scenarios_.awaitsDirect(cursorId)) {
            scenarios_.answerDirect(result, Clock::now());
        } else {
            planner_.answerDirect(cursorId, result, Clock::now());
        }
    });
}

void ClickEngine::setSamples(const std::vector<ScreenSample>& samples,
                            Clock::time_point capturedAt) {
    signal([&] {
        planner_.setSamples(samples, capturedAt);
        scenarios_.setSamples(samples, capturedAt);
    });
}

// ---- Thread du moteur ----

void ClickEngine::loop() {
    Lock lock(mutex_);
    while (!quit_) {
        changed_ = false;
        if (running_ && act(lock)) continue;
        wake_.wait_until(lock, nextEvent(), [this] { return quit_ || changed_; });
    }
}

// Renvoie true si le verrou a été relâché en route : tout est alors à réexaminer.
bool ClickEngine::act(Lock& lock) {
    settleGesture();
    if (held_) return false;
    if (!flight_ && planner_.finished() && scenarios_.finished()) {
        stopByItself(lock);
        return true;
    }
    if (playScenario(lock)) return true;
    const bool direct = sendDirect(lock);
    const bool gesture = sendGesture(lock);
    return direct || gesture;
}

void ClickEngine::settleGesture() {
    if (!flight_) return;
    const auto now = Clock::now();
    if (reply_ == Reply::Pending && now < flight_->deadline) return;

    const auto plannedAt = flight_->plannedAt;
    const bool scenario = flight_->scenario;
    flight_.reset();
    if (reply_ == Reply::Completed) {
        if (scenario) scenarios_.strokeDone(repliedAt_);
        return;
    }
    if (reply_ == Reply::Pending) {
        // Sans réponse, rien ne dit que le geste ait commencé.
        giveBack(scenario, plannedAt, std::max(fingersFrom(), now));
    } else if (touchPause_ > 0ms) {
        touchedUntil_ = std::max(touchedUntil_, repliedAt_ + touchPause_);
        // Les échéances restent en place : la pause peut être levée avant son terme.
        giveBack(scenario, repliedAt_, repliedAt_);
    } else {
        fingersPausedUntil_ = std::max(fingersPausedUntil_, now + kUserTouchPause);
        giveBack(scenario, repliedAt_, fingersFrom());
    }
}

// Le geste n'a pas eu lieu, ou pas en entier : celui qui l'a demandé le refera.
void ClickEngine::giveBack(bool scenario, Clock::time_point cancelledAt, Clock::time_point resumeAt) {
    if (scenario) {
        scenarios_.strokeCancelled(resumeAt);
    } else {
        planner_.rollback(cancelledAt, resumeAt);
    }
}

bool ClickEngine::playScenario(Lock& lock) {
    const auto now = Clock::now();
    if (now < pausedUntil_) return false;
    const auto move = scenarios_.next(now, !flight_ && now >= fingersFrom());
    if (!move) return false;
    if (move->stroke) {
        fly(lock, {*move->stroke}, now, true);
    } else if (move->kind == StepKind::Stop) {
        stopByItself(lock);
    } else {
        lock.unlock();
        if (move->click) {
            direct_(*move->click);
        } else if (deed_) {
            deed_(move->kind, move->scenario);
        }
        lock.lock();
    }
    return true;
}

bool ClickEngine::sendDirect(Lock& lock) {
    const auto now = Clock::now();
    if (now < pausedUntil_) return false;
    const std::vector<DirectClick> clicks = planner_.planDirect(now);
    if (clicks.empty()) return false;
    lock.unlock();
    for (const DirectClick& click : clicks) direct_(click);
    lock.lock();
    return true;
}

bool ClickEngine::sendGesture(Lock& lock) {
    const auto now = Clock::now();
    // Un arrêt a pu arriver pendant sendDirect(). Et un second geste annulerait celui en cours.
    if (!running_ || held_ || flight_ || now < fingersFrom()) return false;
    std::vector<Stroke> strokes = planner_.plan(now);
    if (strokes.empty()) return false;  // nextDue() est alors vide ou plus tard.
    fly(lock, std::move(strokes), now, false);
    return true;
}

void ClickEngine::fly(Lock& lock, std::vector<Stroke> strokes, Clock::time_point plannedAt, bool scenario) {
    const Gesture gesture{++gestureId_, std::move(strokes)};
    flight_ = Flight{gesture.id, plannedAt, Clock::time_point::max(), scenario};
    reply_ = Reply::Pending;

    lock.unlock();
    const bool accepted = dispatch_(gesture);
    lock.lock();
    if (!flight_) return;  // Arrêté ou relancé entre-temps.

    if (accepted) {
        refusals_ = 0;
        flight_->deadline = Clock::now() + gesture.length() + kReplyTimeout;
        return;
    }
    flight_.reset();
    fingersPausedUntil_ = std::max(fingersPausedUntil_, Clock::now() + kRefusalRetry);
    giveBack(scenario, plannedAt, fingersFrom());
    if (++refusals_ >= kMaxRefusals) stopByItself(lock);
}

void ClickEngine::stopByItself(Lock& lock) {
    running_ = false;
    lock.unlock();
    onStopped_();
    lock.lock();
}

ClickEngine::Clock::time_point ClickEngine::nextEvent() const {
    auto next = Clock::now() + kMaxWait;
    const auto consider = [&next](Clock::time_point at) { next = std::min(next, at); };
    if (!running_) return next;
    if (flight_) consider(flight_->deadline);
    if (held_) return next;
    if (const auto due = planner_.nextDirectDue()) consider(std::max(*due, pausedUntil_));
    if (const auto due = scenarios_.nextDue(); due && !(due->finger && flight_)) {
        consider(std::max(due->at, due->finger ? fingersFrom() : pausedUntil_));
    }
    if (flight_) return next;
    if (const auto due = planner_.nextDue()) consider(std::max(*due, fingersFrom()));
    return next;
}

ClickEngine::Clock::time_point ClickEngine::fingersFrom() const {
    return std::max({pausedUntil_, fingersPausedUntil_, touchedUntil_});
}

}  // namespace helix
