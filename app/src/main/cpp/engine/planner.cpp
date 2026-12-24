#include "engine/planner.h"

#include <algorithm>
#include <tuple>
#include <utility>

namespace helix {
namespace {

using namespace std::chrono_literals;

// Un geste coûte environ 13 ms de plus que sa durée : grouper est rentable, mais un geste trop
// long ferait attendre les changements de réglages.
constexpr Millis kBatchWindow{60};
constexpr Millis kMaxAutoPress{40};
constexpr Millis kShortPress{100};  // Au-delà, un appui peut en chevaucher d'autres.
constexpr Millis kGap{1};           // Sans vide, Android verrait deux doigts en même temps.
// Plus long que l'intervalle entre deux captures, 1010 ms sous Android 11 (ScreenCapture.java).
constexpr Millis kColorLifetime{1500};

Millis pressOf(const CursorPlan& plan) {
    if (plan.press > 0ms) return std::min(plan.press, kMaxGestureLength);
    return std::clamp(plan.interval / 2, Millis{1}, kMaxAutoPress);
}

bool isFollower(const CursorPlan& plan) { return plan.after != 0; }

const CursorPlan* find(const ClickPlan& plan, int id) {
    const auto found = std::find_if(plan.begin(), plan.end(),
                                    [id](const CursorPlan& c) { return c.id == id; });
    return found == plan.end() ? nullptr : &*found;
}

}  // namespace

// Le geste en construction : lui seul connaît les limites d'Android.
class Planner::Batch {
public:
    explicit Batch(std::size_t maxStrokes) : maxStrokes_(maxStrokes) {}

    bool empty() const { return strokes_.empty(); }
    Millis window() const { return window_; }

    // Premier début possible à partir de `earliest` ; vide si l'appui ne tient pas dans ce geste.
    std::optional<Millis> startFor(Millis earliest, Millis press) const {
        if (strokes_.size() >= maxStrokes_) return std::nullopt;
        if (press <= kShortPress) earliest = std::max(earliest, shortFree_);
        const Millis start = whenFingerFree(earliest);
        if (start + press > kMaxGestureLength) return std::nullopt;
        return start;
    }

    void add(const Stroke& stroke) {
        strokes_.push_back(stroke);
        if (stroke.press <= kShortPress) {
            shortFree_ = stroke.end() + kGap;
        } else {
            // Rien d'autre ne peut partir avant la fin du geste : autant y mettre les suivants.
            window_ = std::max(window_, stroke.end());
        }
    }

    std::vector<Stroke> take() { return std::move(strokes_); }

private:
    // Un appui qui commence après `at` compte aussi : un appui long le croiserait.
    Millis whenFingerFree(Millis at) const {
        std::size_t down = 0;
        Millis firstUp = kMaxGestureLength;
        for (const Stroke& stroke : strokes_) {
            if (stroke.end() < at) continue;
            ++down;
            firstUp = std::min(firstUp, stroke.end());
        }
        return down < kMaxSimultaneousStrokes ? at : whenFingerFree(firstUp + kGap);
    }

    const std::size_t maxStrokes_;
    std::vector<Stroke> strokes_;
    Millis window_ = kBatchWindow;
    Millis shortFree_{0};
};

// ---- Conditions de clic ----

// Seul endroit où se décide si un curseur dû a le droit de cliquer : plan() et nextDue() passent
// tous deux par ici. Une condition peut cesser d'être vraie avec le temps, mais ne doit le
// devenir que sur un événement (clic, réglage, relevé) : nextDue() ne sait pas annoncer le reste.
bool Planner::mayClick(const Progress& cursor, Time at) {
    return !limitReached(cursor) && colorAllows(cursor, at);
}

bool Planner::limitReached(const Progress& cursor) {
    return cursor.plan.limit > 0 && cursor.done >= cursor.plan.limit;
}

bool Planner::colorAllows(const Progress& cursor, Time at) {
    const ColorCondition& wanted = cursor.plan.color;
    if (wanted.rule == ColorRule::Off) return true;
    if (!cursor.color || at - cursor.color->at >= kColorLifetime) return false;
    if (wanted.recheck && cursor.color->at <= cursor.lastClickEnd) return false;
    const bool present = matches(cursor.color->rgb, wanted.rgb, wanted.tolerance);
    return present == (wanted.rule == ColorRule::Is);
}

// ---- Échéances ----

// Deux appuis d'un même curseur ne se chevauchent jamais, d'où que vienne l'échéance.
void Planner::schedule(Progress& cursor, Time beat) {
    cursor.beat = beat;
    cursor.due = std::max(beat, cursor.lastClickEnd + kGap);
}

std::optional<Planner::Time> Planner::nextDue() const {
    std::optional<Time> next;
    for (const Progress& cursor : cursors_) {
        // Une condition a pu expirer depuis l'échéance : on juge à l'heure du dernier plan().
        if (!cursor.due || !mayClick(cursor, std::max(*cursor.due, lastPlan_))) continue;
        if (!next || *cursor.due < *next) next = cursor.due;
    }
    return next;
}

std::vector<Stroke> Planner::plan(Time now) {
    lastPlan_ = now;
    history_.clear();
    for (const Progress& cursor : cursors_) history_.push_back({Time::min(), cursor});
    Batch batch(maxStrokes_);
    while (const auto pick = pickNext(batch, now)) {
        const CursorPlan& plan = pick->cursor->plan;
        batch.add({plan.id, plan.at, pick->start, pressOf(plan)});
        countClick(*pick->cursor, now + pick->start);
    }
    return batch.take();
}

// Celui qui peut partir le plus tôt ; à égalité le plus tôt dû, puis l'ordre du plan.
std::optional<Planner::Pick> Planner::pickNext(const Batch& batch, Time now) {
    std::optional<Pick> best;
    for (Progress& cursor : cursors_) {
        if (!cursor.due || *cursor.due >= now + batch.window()) continue;
        const Millis wait = std::max(Millis{0}, std::chrono::ceil<Millis>(*cursor.due - now));
        const auto start = batch.startFor(wait, pressOf(cursor.plan));
        if (!start || !mayClick(cursor, now + *start)) continue;
        if (!best || std::tie(*start, *cursor.due) < std::tie(best->start, *best->cursor->due)) {
            best = Pick{&cursor, *start};
        }
    }
    // Un geste commence toujours par un appui : trop tôt, on rappellera à nextDue().
    if (best && batch.empty() && best->start > 0ms) return std::nullopt;
    return best;
}

void Planner::countClick(Progress& cursor, Time start) {
    const Time end = start + pressOf(cursor.plan);
    ++cursor.done;
    cursor.lastClickEnd = end;
    if (isFollower(cursor.plan)) {
        cursor.due.reset();
    } else {
        // Compter depuis l'heure idéale évite la dérive ; en retard d'un intervalle entier, les
        // clics manqués sont abandonnés plutôt que rattrapés en rafale.
        const Millis interval = draw(cursor.plan.interval, cursor.plan.intervalUpTo);
        const bool missed = start - cursor.beat >= interval;
        schedule(cursor, (missed ? start : cursor.beat) + interval);
    }
    history_.push_back({end, cursor});
    wakeFollowers(cursor.plan.id, end);
}

void Planner::wakeFollowers(int leader, Time clickEnd) {
    for (Progress& cursor : cursors_) {
        // Une échéance déjà en attente est gardée : la repousser à chaque clic du curseur suivi
        // empêcherait un suiveur à long délai de cliquer un jour.
        if (cursor.plan.after != leader || cursor.due || limitReached(cursor)) continue;
        cursor.delay = draw(cursor.plan.afterDelay, cursor.plan.afterDelayUpTo);
        schedule(cursor, clickEnd + cursor.delay);
        history_.push_back({clickEnd, cursor});
    }
}

void Planner::rollback(Time cancelledAt, Time resumeAt) {
    for (Progress& cursor : cursors_) {
        rewind(cursor, cancelledAt);
        if (cursor.due && *cursor.due < resumeAt) schedule(cursor, resumeAt);
    }
    history_.clear();
}

// S'arrête au premier état jamais atteint, même si un suivant l'aurait été : pendant l'appui long
// d'un suiveur, un clic du curseur suivi suppose cet appui déjà fait.
// Refaire les calculs au lieu de relire les états tirerait d'autres attentes au hasard.
void Planner::rewind(Progress& cursor, Time to) const {
    const std::optional<Reading> latest = cursor.color;
    for (const Step& step : history_) {
        if (step.cursor.plan.id != cursor.plan.id) continue;
        if (step.since >= to) break;
        cursor = step.cursor;
    }
    cursor.color = latest;
}

// ---- Réglages ----

void Planner::start(ClickPlan plan, Time firstClick) {
    cursors_ = adapted({}, plan, firstClick);
    history_.clear();
    lastPlan_ = Time::min();
}

void Planner::update(ClickPlan plan, Time now) {
    cursors_ = adapted(cursors_, plan, now);
    // Un geste peut être en cours : son annulation doit rendre l'ancienne progression, pas les
    // anciens réglages.
    std::erase_if(history_, [&](const Step& s) { return !find(plan, s.cursor.plan.id); });
    for (Step& step : history_) {
        const CursorPlan& entry = *find(plan, step.cursor.plan.id);
        adapt(step.cursor, entry, find(plan, entry.after) != nullptr, now);
    }
}

std::vector<Planner::Progress> Planner::adapted(const std::vector<Progress>& cursors,
                                                const ClickPlan& plan, Time now) {
    std::vector<Progress> result;
    result.reserve(plan.size());
    for (const CursorPlan& entry : plan) {
        const auto known = std::find_if(cursors.begin(), cursors.end(), [&](const Progress& c) {
            return c.plan.id == entry.id;
        });
        if (known != cursors.end()) {
            adapt(result.emplace_back(*known), entry, find(plan, entry.after) != nullptr, now);
        } else {
            Progress& added = result.emplace_back();
            added.plan = entry;
            if (!isFollower(entry)) schedule(added, now);
        }
    }
    return result;
}

void Planner::adapt(Progress& cursor, const CursorPlan& plan, bool leaderPresent, Time now) {
    const CursorPlan previous = std::exchange(cursor.plan, plan);
    if (plan.at.x != previous.at.x || plan.at.y != previous.at.y) {
        cursor.color.reset();
        cursor.movedAt = now;
    }
    if (isFollower(plan) && (plan.after != previous.after || !leaderPresent)) {
        cursor.due.reset();
    } else if (plan.after != previous.after) {
        schedule(cursor, now);
    } else if (cursor.due && isFollower(plan)) {
        // Un tirage en attente tient, sauf si ses bornes changent : il est alors refait, toujours
        // compté depuis la fin du clic suivi, peut-être encore en cours.
        if (plan.afterDelay == previous.afterDelay &&
            plan.afterDelayUpTo == previous.afterDelayUpTo) {
            return;
        }
        const Time clickEnd = cursor.beat - cursor.delay;
        cursor.delay = draw(plan.afterDelay, plan.afterDelayUpTo);
        schedule(cursor, clickEnd + cursor.delay);
    } else if (cursor.due && now + std::max(plan.interval, plan.intervalUpTo) < *cursor.due) {
        // Passer de 10 h à 50 ms doit se sentir tout de suite.
        schedule(cursor, now + draw(plan.interval, plan.intervalUpTo));
    }
}

Millis Planner::draw(Millis from, Millis upTo) {
    if (upTo <= from) return from;
    return Millis{std::uniform_int_distribution<Millis::rep>{from.count(), upTo.count()}(random_)};
}

void Planner::setColors(const std::vector<ColorSample>& samples, Time capturedAt) {
    for (const ColorSample& sample : samples) {
        for (Progress& cursor : cursors_) {
            if (cursor.plan.id != sample.cursorId || capturedAt < cursor.movedAt) continue;
            if (cursor.color && capturedAt < cursor.color->at) continue;
            cursor.color = Reading{sample.rgb, capturedAt};
        }
    }
}

// ---- État ----

// Seule la limite de clics est définitive : une couleur peut toujours revenir. Une condition qui
// ne pourrait plus jamais redevenir vraie serait à ajouter ici, sinon l'appli resterait « en
// marche » sans rien faire.
// Un suiveur sans échéance n'a pas à être examiné : s'il peut encore cliquer, c'est qu'un curseur
// en amont a une échéance. Des curseurs qui s'attendent en rond n'en ont aucune.
bool Planner::finished() const {
    return std::none_of(cursors_.begin(), cursors_.end(), [](const Progress& cursor) {
        return cursor.due && !limitReached(cursor);
    });
}

}  // namespace helix
