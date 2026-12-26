#include "engine/planner.h"

#include <algorithm>
#include <tuple>
#include <utility>

#include "engine/gesture_batch.h"

namespace helix {
namespace {

using namespace std::chrono_literals;

constexpr Millis kBriefGesture{150};

bool isFollower(const CursorPlan& plan) { return plan.after != 0; }
// Un autre curseur le fait cliquer : il n'a pas d'échéance à lui.
bool isDriven(const CursorPlan& plan) { return plan.after != 0 || plan.before != 0; }

bool contains(const ClickPlan& plan, int id) {
    return std::any_of(plan.begin(), plan.end(), [id](const CursorPlan& c) { return c.id == id; });
}

}  // namespace

// ---- Conditions de clic ----

// Seul endroit où se décide si un curseur dû a le droit de cliquer, au doigt comme en direct. Une
// condition peut cesser d'être vraie avec le temps, mais ne doit le devenir que sur un événement
// (clic, réglage, relevé) : nextDue() et nextDirectDue() ne savent pas annoncer le reste.
bool Planner::mayClick(const Progress& cursor, Time at) {
    return !limitReached(cursor) && screenAllows(cursor, at);
}

bool Planner::limitReached(const Progress& cursor) {
    return cursor.plan.limit > 0 && !cursor.plan.inRounds() && cursor.done >= cursor.plan.limit;
}

// Une série vient de finir : la suivante demande une image de l'écran d'après son dernier clic.
bool Planner::roundDone(const Progress& cursor) {
    return cursor.plan.inRounds() && cursor.done > 0 && cursor.done % cursor.plan.limit == 0;
}

bool Planner::screenAllows(const Progress& cursor, Time at) {
    const ScreenCondition& wanted = cursor.plan.watch;
    if (!wanted.active()) return true;
    if (!cursor.reading || at - cursor.reading->at >= kReadingLifetime) return false;
    const bool lookAgain = wanted.recheck || roundDone(cursor);
    const bool clicked = cursor.lastClickEnd != Time::min();
    // Demandée trop tôt après le clic, l'image montre encore ce que l'appli va changer.
    if (lookAgain && clicked && cursor.reading->at <= cursor.lastClickEnd + Millis{wanted.settle.ms}) {
        return false;
    }
    return fits(wanted, cursor.reading->seen);
}

Point Planner::spotOf(const Progress& cursor) {
    return cursor.plan.watch.clicksOnTarget() && cursor.reading ? cursor.reading->seen.at
                                                                : cursor.plan.at;
}

// Un appui long demandé n'a pas d'équivalent en direct.
bool Planner::usesFinger(const Progress& cursor, Time at) {
    return cursor.plan.method == ClickMethod::Finger || cursor.plan.press > kShortPress ||
           at < cursor.fingerUntil;
}

Planner::Turn Planner::turnOf(const Progress& cursor, Time from) const {
    const auto next = [this](const Progress& waiting, Time at) {
        return std::find_if(cursors_.begin(), cursors_.end(), [&](const Progress& other) {
            return other.plan.before == waiting.plan.id && !other.served &&
                   (other.request || mayClick(other, at));
        });
    };
    Time at = std::max(*cursor.due, from);
    while (true) {
        const Progress* turn = &cursor;
        // Autant de pas que de curseurs au plus : un plan abîmé pourrait tourner en rond.
        for (std::size_t step = 0; step < cursors_.size(); ++step) {
            const auto first = next(*turn, at);
            if (first == cursors_.end()) break;
            turn = &*first;
        }
        // Il peut finir son dernier clic, ou attendre après celui d'avant lui. D'ici là, sa condition
        // peut cesser d'être remplie.
        const Time due = std::max({*cursor.due, turn->lastClickEnd + kGap, turn->notBefore});
        if (due <= at || turn->request) return {const_cast<Progress*>(turn), due};
        at = due;
    }
}

// ---- Échéances ----

// Deux appuis d'un même curseur ne se chevauchent jamais, d'où que vienne l'échéance.
void Planner::schedule(Progress& cursor, Time beat) {
    cursor.beat = beat;
    cursor.due = std::max({beat, cursor.lastClickEnd + kGap, cursor.notBefore});
}

void Planner::hold(Progress& target, Time clickEnd, Millis delay) {
    target.notBefore = std::max(target.notBefore, clickEnd + delay);
    if (target.due) schedule(target, target.beat);
}

void Planner::countClick(Progress& cursor, Time start, Time end) {
    ++cursor.done;
    cursor.lastClickStart = start;
    cursor.lastClickEnd = end;
    if (!isDriven(cursor.plan)) {
        // Compter depuis l'heure idéale évite la dérive ; en retard d'un intervalle entier, les
        // clics manqués sont abandonnés plutôt que rattrapés en rafale.
        const Millis interval = draw(cursor.plan.interval, cursor.plan.intervalUpTo);
        const bool missed = start - cursor.beat >= interval;
        schedule(cursor, (missed ? start : cursor.beat) + interval);
    } else if (cursor.due) {
        schedule(cursor, cursor.beat);  // Réveillé de nouveau avant la fin de ce clic.
    }
}

// Une échéance déjà en attente est gardée : la repousser à chaque clic du curseur suivi
// empêcherait un suiveur à long délai de cliquer un jour. Un clic déjà lancé, mais dont l'heure
// n'est pas venue, attend encore lui aussi.
bool Planner::wake(Progress& follower, Time clickEnd) {
    if (follower.due || clickEnd <= follower.lastClickStart || limitReached(follower)) return false;
    follower.delay = draw(follower.plan.linkDelay, follower.plan.linkDelayUpTo);
    schedule(follower, clickEnd + follower.delay);
    return true;
}

Millis Planner::draw(Millis from, Millis upTo) {
    if (upTo <= from) return from;
    return Millis{std::uniform_int_distribution<Millis::rep>{from.count(), upTo.count()}(random_)};
}

// ---- Doigts simulés ----

std::optional<Planner::Time> Planner::nextDue() const {
    std::optional<Time> next;
    for (const Progress& cursor : cursors_) {
        if (!cursor.due || cursor.request) continue;
        // Une condition a pu expirer depuis l'échéance : on juge à l'heure du dernier plan().
        const Turn turn = turnOf(cursor, lastPlan_);
        const Time at = std::max(turn.due, lastPlan_);
        if (turn.cursor->request || !usesFinger(*turn.cursor, at) || !mayClick(cursor, at)) continue;
        if (!next || turn.due < *next) next = turn.due;
    }
    return next;
}

std::vector<Stroke> Planner::plan(Time now) {
    lastPlan_ = now;
    history_.clear();
    GestureBatch batch(maxStrokes_, briefGestures_ ? kBriefGesture : kMaxGestureLength);
    while (const auto pick = pickNext(batch, now)) {
        const CursorPlan& plan = pick->cursor->plan;
        const Point spot = spotOf(*pick->cursor);
        std::optional<Swipe> swipe = plan.swipe;
        if (swipe) swipe->to = swipe->to + (spot - plan.at);  // Le glissement part de l'image.
        batch.add({plan.id, spot, pick->start, pressOf(plan), swipe});
        place(*pick->cursor, now + pick->start);
    }
    return batch.take();
}

// Celui qui peut partir le plus tôt ; à égalité le plus tôt dû, puis l'ordre du plan.
std::optional<Planner::Pick> Planner::pickNext(const GestureBatch& batch, Time now) {
    std::optional<Pick> best;
    for (Progress& cursor : cursors_) {
        if (!cursor.due || cursor.request || *cursor.due >= now + batch.window()) continue;
        const Turn turn = turnOf(cursor, now);
        if (turn.cursor->request || turn.due >= now + batch.window()) continue;
        const Millis wait = std::max(Millis{0}, std::chrono::ceil<Millis>(turn.due - now));
        const auto start = batch.startFor(wait, pressOf(turn.cursor->plan));
        if (!start || !usesFinger(*turn.cursor, now + *start)) continue;
        if (!mayClick(cursor, now + *start) || !mayClick(*turn.cursor, now + *start)) continue;
        if (!best || std::tie(*start, turn.due) < std::tie(best->start, best->due)) {
            best = Pick{turn.cursor, *start, turn.due};
        }
    }
    // Un geste commence toujours par un appui : trop tôt, on rappellera à nextDue().
    if (best && batch.empty() && best->start > 0ms) return std::nullopt;
    return best;
}

void Planner::place(Progress& cursor, Time start) {
    const Time end = start + pressOf(cursor.plan);
    remember(cursor);
    cursor.due.reset();
    countClick(cursor, start, end);
    if (Progress* target = find(cursor.plan.before)) {
        cursor.served = true;
        remember(*target);
        const Millis lag = usesFinger(*target, end) ? Millis{0} : kGestureLag;
        hold(*target, end, draw(cursor.plan.linkDelay, cursor.plan.linkDelayUpTo) + lag);
        history_.push_back({end, *target});
    }
    history_.push_back({end, cursor});
    for (Progress& other : cursors_) {
        if (other.plan.before != cursor.plan.id || !other.served) continue;
        remember(other);
        other.served = false;
        history_.push_back({end, other});
    }
    for (Progress& follower : cursors_) {
        if (follower.plan.after != cursor.plan.id) continue;
        if (usesFinger(follower, end)) {
            remember(follower);
            if (wake(follower, end)) history_.push_back({end, follower});
        } else {
            // Pas tout de suite : il aura cliqué, et sera de nouveau libre, avant l'appui suivant.
            wakes_.push_back({end, cursor.plan.id, follower.plan.id});
        }
    }
}

// Garde l'état d'avant le geste, la première fois que celui-ci change un curseur.
void Planner::remember(const Progress& cursor) {
    const bool known = std::any_of(history_.begin(), history_.end(), [&](const Step& step) {
        return step.cursor.plan.id == cursor.plan.id;
    });
    if (!known) history_.push_back({Time::min(), cursor});
}

void Planner::rollback(Time cancelledAt, Time resumeAt) {
    for (Progress& cursor : cursors_) {
        rewind(cursor, cancelledAt);
        if (cursor.due && *cursor.due < resumeAt && usesFinger(cursor, cancelledAt)) {
            schedule(cursor, resumeAt);
        }
    }
    history_.clear();
    std::erase_if(wakes_, [&](const Wake& wake) { return wake.clickEnd >= cancelledAt; });
}

// S'arrête au premier état jamais atteint, même si un suivant l'aurait été : pendant l'appui long
// d'un suiveur, un clic du curseur suivi suppose cet appui déjà fait.
// Refaire les calculs au lieu de relire les états tirerait d'autres attentes au hasard.
void Planner::rewind(Progress& cursor, Time to) const {
    for (const Step& step : history_) {
        if (step.cursor.plan.id != cursor.plan.id) continue;
        if (step.since >= to) break;
        cursor = step.cursor;
    }
}

// ---- Réglages ----

void Planner::start(ClickPlan plan, Time firstClick) {
    for (const Progress& cursor : cursors_) disown(cursor);
    cursors_.clear();
    for (const CursorPlan& entry : plan) cursors_.push_back(added(entry, firstClick));
    history_.clear();
    wakes_.clear();
    lastPlan_ = Time::min();
    lastDirect_ = Time::min();
}

void Planner::update(ClickPlan plan, Time now) {
    for (const Progress& cursor : cursors_) {
        if (!contains(plan, cursor.plan.id)) disown(cursor);
    }
    std::erase_if(history_, [&](const Step& s) { return !contains(plan, s.cursor.plan.id); });
    std::erase_if(wakes_, [&](const Wake& w) {
        return !contains(plan, w.leader) || !contains(plan, w.follower);
    });

    std::vector<Progress> next;
    next.reserve(plan.size());
    for (const CursorPlan& entry : plan) {
        const bool leaderPresent = contains(plan, entry.after != 0 ? entry.after : entry.before);
        apply(entry.id, [&](Progress& cursor) { adapt(cursor, entry, leaderPresent, now); });
        const Progress* known = find(entry.id);
        next.push_back(known ? *known : added(entry, now));
    }
    cursors_ = std::move(next);
}

Planner::Progress Planner::added(const CursorPlan& plan, Time firstClick) {
    Progress cursor;
    cursor.plan = plan;
    if (!isDriven(plan)) schedule(cursor, firstClick);
    return cursor;
}

void Planner::adapt(Progress& cursor, const CursorPlan& plan, bool leaderPresent, Time now) {
    const CursorPlan previous = std::exchange(cursor.plan, plan);
    if (plan.inRounds() != previous.inRounds()) cursor.done = 0;  // Un autre décompte.
    const bool otherTarget = !plan.watch.seeksSameAs(previous.watch);
    if (plan.at.x != previous.at.x || plan.at.y != previous.at.y || otherTarget) {
        cursor.reading.reset();
        cursor.movedAt = now;
        cursor.fingerUntil = Time::min();  // Il y a peut-être un bouton à la nouvelle place.
    }
    const bool otherLink = plan.after != previous.after || plan.before != previous.before;
    if (isDriven(plan) && (otherLink || !leaderPresent)) {
        cursor.due.reset();
        cursor.served = false;
    } else if (otherLink) {
        cursor.served = false;
        schedule(cursor, now);
    } else if (cursor.due && isFollower(plan)) {
        // Un tirage en attente tient, sauf si ses bornes changent : il est alors refait, toujours
        // compté depuis la fin du clic suivi, peut-être encore en cours.
        if (plan.linkDelay == previous.linkDelay &&
            plan.linkDelayUpTo == previous.linkDelayUpTo) {
            return;
        }
        const Time clickEnd = cursor.beat - cursor.delay;
        cursor.delay = draw(plan.linkDelay, plan.linkDelayUpTo);
        schedule(cursor, clickEnd + cursor.delay);
    } else if (cursor.due && now + std::max(plan.interval, plan.intervalUpTo) < *cursor.due) {
        // Passer de 10 h à 50 ms doit se sentir tout de suite.
        schedule(cursor, now + draw(plan.interval, plan.intervalUpTo));
    }
}

void Planner::setSamples(const std::vector<ScreenSample>& samples, Time capturedAt) {
    for (const ScreenSample& sample : samples) {
        apply(sample.cursorId, [&](Progress& cursor) {
            const bool newer = !cursor.reading || capturedAt >= cursor.reading->at;
            if (newer && capturedAt >= cursor.movedAt) {
                cursor.reading = Reading{sample, capturedAt};
                // Une série interrompue ne se termine pas plus tard : la suivante sera entière.
                if (cursor.plan.inRounds() && !fits(cursor.plan.watch, sample)) {
                    cursor.done = 0;
                }
            }
        });
    }
}

// ---- État ----

Planner::Progress* Planner::find(int id) {
    const auto found = std::find_if(cursors_.begin(), cursors_.end(),
                                    [id](const Progress& c) { return c.plan.id == id; });
    return found == cursors_.end() ? nullptr : &*found;
}

// Seule la limite de clics est définitive : une couleur peut toujours revenir. Une condition qui
// ne pourrait plus jamais redevenir vraie serait à ajouter ici, sinon l'appli resterait « en
// marche » sans rien faire.
// Un suiveur sans échéance n'a pas à être examiné : s'il peut encore cliquer, c'est qu'un curseur
// en amont a une échéance. Des curseurs qui s'attendent en rond n'en ont aucune.
bool Planner::finished() const {
    return wakes_.empty() &&
           std::none_of(cursors_.begin(), cursors_.end(), [](const Progress& cursor) {
               return (cursor.due || cursor.request) && !limitReached(cursor);
           });
}

}  // namespace helix
