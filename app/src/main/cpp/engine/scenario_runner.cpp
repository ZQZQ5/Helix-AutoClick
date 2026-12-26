#include "engine/scenario_runner.h"

#include <algorithm>
#include <utility>

#include "engine/gesture_batch.h"

namespace helix {
namespace {

using namespace std::chrono_literals;

// Sans image de l'écran depuis ce temps, une condition compte comme non remplie : une lecture qui ne vient
// jamais ne doit pas bloquer les scénarios suivants.
constexpr Millis kBlind{2000};
constexpr Millis kLeastRest{50};  // Des scénarios sans clic tourneraient sinon à vide.
// Le temps que Helix s'efface et que la capture soit prise, avant de changer l'écran.
constexpr Millis kShotPause{400};
constexpr auto kAnswerTimeout = 6s;
constexpr auto kSilencePause = 1s;
constexpr auto kFingerFallback = 3s;

}  // namespace

// ---- Réglages ----

void ScenarioRunner::start(ScenarioPlans plans, Time first) {
    plans_ = std::move(plans);
    readings_.clear();
    validFrom_.clear();
    lives_.clear();
    playing_ = 0;
    flying_ = false;
    asked_.reset();
    lookFrom_ = notBefore_ = first;
    lastClickEnd_ = fingerUntil_ = Time::min();
    callBack(first);
}

void ScenarioRunner::update(ScenarioPlans plans, Time now) {
    const ClickPlan before = watchedBy({}, plans_);
    const ClickPlan after = watchedBy({}, plans);
    for (const CursorPlan& wanted : after) {
        const auto known = std::find_if(before.begin(), before.end(),
                                        [&](const CursorPlan& c) { return c.id == wanted.id; });
        if (known != before.end() && known->at == wanted.at && known->watch.seeksSameAs(wanted.watch)) continue;
        readings_.erase(wanted.id);
        validFrom_[wanted.id] = now;
    }
    if (const ScenarioPlan* current = find(playing_)) {
        const auto same = std::find(plans.begin(), plans.end(), *current);
        if (same == plans.end()) {
            playing_ = 0;
            flying_ = false;
            asked_.reset();
            lookFrom_ = std::max(lookFrom_, now + kLeastRest);
        }
    }
    // Supprimé ou modifié : son compte repart de zéro.
    std::erase_if(lives_, [&](const auto& life) {
        const ScenarioPlan* known = find(life.first);
        return !known || std::find(plans.begin(), plans.end(), *known) == plans.end();
    });
    plans_ = std::move(plans);
    callBack(now);
}

const ScenarioPlan* ScenarioRunner::find(int id) const {
    const auto found = std::find_if(plans_.begin(), plans_.end(), [id](const ScenarioPlan& p) { return p.id == id; });
    return id == 0 || found == plans_.end() ? nullptr : &*found;
}

// ---- Conditions ----

void ScenarioRunner::setSamples(const std::vector<ScreenSample>& samples, Time capturedAt) {
    for (const ScreenSample& sample : samples) {
        const auto from = validFrom_.find(sample.cursorId);
        if (from != validFrom_.end() && capturedAt < from->second) continue;
        const auto known = readings_.find(sample.cursorId);
        if (known == readings_.end() || capturedAt >= known->second.at) readings_[sample.cursorId] = {sample, capturedAt};
    }
    rearm(capturedAt);
}

void ScenarioRunner::rearm(Time now) {
    for (const ScenarioPlan& plan : plans_) {
        const auto life = lives_.find(plan.id);
        if (life == lives_.end() || life->second.armed || plan.conditions.empty()) continue;
        // Seule une image d'après la dernière action prouve quelque chose.
        if (plan.id != playing_ && look(plan, lookFrom_, now, false) == Truth::No) life->second.armed = true;
    }
}

ScenarioRunner::Truth ScenarioRunner::look(const CursorPlan& wanted, Time since, Time now, bool guess) {
    const auto known = readings_.find(wanted.id);
    if (known != readings_.end() && known->second.at >= since && now - known->second.at < kReadingLifetime) {
        return fits(wanted.watch, known->second.seen) ? Truth::Yes : Truth::No;
    }
    if (!guess) return Truth::Unknown;
    const Time blindSince = known == readings_.end() ? since : std::max(since, known->second.at);
    if (now - blindSince >= kBlind) return Truth::No;
    callBack(blindSince + kBlind);
    return Truth::Unknown;
}

ScenarioRunner::Truth ScenarioRunner::look(const ScenarioPlan& plan, Time since, Time now, bool guess) {
    const bool any = plan.match == MatchKind::Any && !plan.conditions.empty();
    // Ce qui suffit à trancher, sans attendre les autres conditions.
    const Truth decisive = any ? Truth::Yes : Truth::No;
    bool unknown = false;
    for (const CursorPlan& condition : plan.conditions) {
        const Truth truth = look(condition, since, now, guess);
        if (truth == decisive) return decisive;
        unknown = unknown || truth == Truth::Unknown;
    }
    return unknown ? Truth::Unknown : any ? Truth::No : Truth::Yes;
}

bool ScenarioRunner::exhausted(const ScenarioPlan& plan) const {
    const auto life = lives_.find(plan.id);
    if (life == lives_.end()) return false;
    if (plan.limit > 0 && life->second.runs >= plan.limit) return true;
    // « Chaque fois que » sans condition : une seule fois.
    return plan.eachTime && plan.conditions.empty() && !life->second.armed;
}

bool ScenarioRunner::finished() const {
    return playing_ == 0 && std::all_of(plans_.begin(), plans_.end(),
                                        [this](const ScenarioPlan& plan) { return exhausted(plan); });
}

// ---- Jouer ----

void ScenarioRunner::callBack(Time at, bool finger) {
    if (!due_ || at < due_->at) due_ = Due{at, finger};
}

Millis ScenarioRunner::draw(Millis from, Millis upTo) {
    if (upTo <= from) return from;
    return Millis{std::uniform_int_distribution<Millis::rep>{from.count(), upTo.count()}(random_)};
}

std::optional<ScenarioRunner::Move> ScenarioRunner::next(Time now, bool fingers) {
    due_.reset();
    // Au plus un tour de plus que d'actions : les attentes nulles s'enchaînent sans rendre la main.
    for (std::size_t turn = 0; turn <= kMaxSteps + 1; ++turn) {
        const ScenarioPlan* plan = find(playing_);
        if (!plan) {
            if (now < lookFrom_) {
                callBack(lookFrom_);
                return std::nullopt;
            }
            plan = choose(now);
            if (!plan) return std::nullopt;
            begin(*plan, now);
        }
        if (step_ >= plan->steps.size()) {
            if (now < notBefore_) {
                callBack(notBefore_);
                return std::nullopt;
            }
            end(*plan, now, true);
            continue;
        }
        const auto before = std::pair(step_, clicks_);
        const std::optional<Move> move = play(*plan, now, fingers);
        // Rien à montrer, mais on a avancé : à la suite.
        if (move || (playing_ == plan->id && std::pair(step_, clicks_) == before)) return move;
    }
    callBack(now + kLeastRest);
    return std::nullopt;
}

const ScenarioPlan* ScenarioRunner::choose(Time now) {
    for (const ScenarioPlan& plan : plans_) {
        if (exhausted(plan)) continue;
        switch (look(plan, lookFrom_, now, true)) {
            case Truth::No: continue;
            // On ne sait pas encore : un scénario moins prioritaire ne doit pas passer devant.
            case Truth::Unknown: return nullptr;
            case Truth::Yes: break;
        }
        if (!plan.eachTime || lives_[plan.id].armed) return &plan;
    }
    return nullptr;
}

void ScenarioRunner::begin(const ScenarioPlan& plan, Time now) {
    playing_ = plan.id;
    step_ = 0;
    clicks_ = 0;
    stepSince_ = notBefore_ = now;
    target_ = {};
    for (const CursorPlan& condition : plan.conditions) {
        if (!condition.watch.clicksOnTarget()) continue;
        const auto reading = readings_.find(condition.id);
        if (reading == readings_.end() || !fits(condition.watch, reading->second.seen)) continue;
        target_ = reading->second.seen;
        break;
    }
}

void ScenarioRunner::end(const ScenarioPlan& plan, Time now, bool complete) {
    Life& life = lives_[plan.id];
    if (complete) ++life.runs;
    life.armed = !plan.eachTime;
    playing_ = 0;
    lookFrom_ = now + std::max(plan.rest, kLeastRest);
}

void ScenarioRunner::nextStep(Time from) {
    ++step_;
    clicks_ = 0;
    stepSince_ = from;
}

std::optional<ScenarioRunner::Move> ScenarioRunner::play(const ScenarioPlan& plan, Time now, bool fingers) {
    if (flying_) return std::nullopt;
    if (asked_) {
        if (now < asked_->deadline) {
            callBack(asked_->deadline);
            return std::nullopt;
        }
        answerDirect(DirectResult::NoAnswer, now);
        due_.reset();
        return std::nullopt;  // Ce clic est compté : next() reprend.
    }
    const StepPlan& step = plan.steps[step_];
    const bool pointsNowhere = step.kind == StepKind::ClickTarget && target_.cursorId == 0;
    if (pointsNowhere) {  // « Une seule » des conditions a suffi, et ce n'est pas celle qui se clique.
        nextStep(now);
        return std::nullopt;
    }
    if (now < notBefore_) {
        callBack(notBefore_, step.kind == StepKind::ClickTarget);
        return std::nullopt;
    }
    switch (step.kind) {
        case StepKind::Wait:
            notBefore_ = now + step.wait;
            nextStep(notBefore_);
            return std::nullopt;
        case StepKind::Cursor: return clickCursor(plan, step, now, fingers);
        case StepKind::ClickTarget: {
            if (!fingers) {
                callBack(now, true);
                return std::nullopt;
            }
            flying_ = true;
            Move move{plan.id, step.kind};
            move.stroke = Stroke{target_.cursorId, target_.at, 0ms, pressOf(CursorPlan{})};
            return move;
        }
        case StepKind::Screenshot:
        case StepKind::Notify:
        case StepKind::Stop: break;
    }
    if (step.kind == StepKind::Screenshot) notBefore_ = now + kShotPause;
    nextStep(now);
    return Move{plan.id, step.kind};
}

std::optional<ScenarioRunner::Move> ScenarioRunner::clickCursor(const ScenarioPlan& plan, const StepPlan& step,
                                                                Time now, bool fingers) {
    const CursorPlan& cursor = step.cursor;
    Point spot = cursor.at;
    if (cursor.watch.active()) {
        // Comme pour tout curseur : une image d'après son dernier clic, si on le lui demande.
        const bool clickedBefore = lastClickEnd_ != Time::min();
        Time since = clickedBefore ? lastClickEnd_ : Time::min();
        if (clickedBefore && cursor.watch.recheck) since += Millis{cursor.watch.settle.ms};
        const auto reading = readings_.find(cursor.id);
        const bool seen = reading != readings_.end() && reading->second.at >= since &&
                          now - reading->second.at < kReadingLifetime && fits(cursor.watch, reading->second.seen);
        if (!seen) {
            const Time deadline = stepSince_ + step.wait;
            if (step.wait > 0ms && now >= deadline) {
                end(plan, now, false);  // Il n'est jamais venu : on regarde de nouveau tout l'écran.
            } else if (step.wait > 0ms) {
                callBack(deadline);
            }
            return std::nullopt;
        }
        if (cursor.watch.clicksOnTarget()) spot = reading->second.seen.at;
    }

    Move move{plan.id, step.kind};
    if (cursor.method == ClickMethod::Direct && cursor.press <= kShortPress && now >= fingerUntil_) {
        asked_ = Asked{cursor.id, now + kAnswerTimeout};
        move.click = DirectClick{cursor.id, spot, 0ms};
        return move;
    }
    if (!fingers) {
        callBack(now, true);
        return std::nullopt;
    }
    std::optional<Swipe> swipe = cursor.swipe;
    if (swipe) swipe->to = swipe->to + (spot - cursor.at);
    flying_ = true;
    move.stroke = Stroke{cursor.id, spot, 0ms, pressOf(cursor), swipe};
    return move;
}

void ScenarioRunner::clicked(Time end) {
    lastClickEnd_ = end;
    notBefore_ = end + kGap;
    const ScenarioPlan* plan = find(playing_);
    if (!plan || step_ >= plan->steps.size()) return;
    const StepPlan& step = plan->steps[step_];
    if (++clicks_ < step.times) {
        const CursorPlan& cursor = step.cursor;  // Celui par défaut pour ClickTarget : 100 ms.
        notBefore_ = std::max(notBefore_, end + draw(cursor.interval, cursor.intervalUpTo));
        stepSince_ = end;
    } else {
        nextStep(end);
    }
}

void ScenarioRunner::strokeDone(Time end) {
    if (!std::exchange(flying_, false)) return;  // Modifié entre-temps.
    clicked(end);
    callBack(notBefore_);
}

void ScenarioRunner::strokeCancelled(Time resumeAt) {
    if (!std::exchange(flying_, false)) return;
    notBefore_ = std::max(notBefore_, resumeAt);
    callBack(notBefore_, true);
}

void ScenarioRunner::answerDirect(DirectResult result, Time now) {
    if (!asked_) return;
    asked_.reset();
    if (result == DirectResult::NothingThere) {
        fingerUntil_ = now + kFingerFallback;
    } else {
        // Sans réponse, le clic peut encore avoir lieu un peu plus tard.
        clicked(result == DirectResult::NoAnswer ? now + kSilencePause : now);
    }
    callBack(now);
}

}  // namespace helix
