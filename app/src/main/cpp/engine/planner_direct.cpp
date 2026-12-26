// Les clics directs du Planner : demandés à leur heure, comptés à la réponse. Tout ce qui arrive
// ici est réel et immédiat, même pendant un geste prévu d'avance.
#include <algorithm>
#include <utility>

#include "engine/gesture_batch.h"
#include "engine/planner.h"

namespace helix {
namespace {

using namespace std::chrono_literals;

constexpr auto kAnswerTimeout = 6s;  // Au-delà, la réponse n'arrivera plus.
constexpr auto kSilencePause = 1s;   // Une appli qui ne répond pas n'a pas besoin de plus de clics.
constexpr auto kFingerFallback = 3s;

}  // namespace

std::optional<Planner::Time> Planner::nextDirectDue() const {
    std::optional<Time> next;
    const auto consider = [&next](Time at) { next = next ? std::min(*next, at) : at; };
    for (const Wake& wake : wakes_) consider(wake.clickEnd + kGestureLag);
    for (const Stray& stray : strays_) consider(stray.deadline);
    for (const Progress& cursor : cursors_) {
        if (cursor.request) consider(cursor.request->deadline);
        if (cursor.request || !cursor.due) continue;
        const Turn turn = turnOf(cursor, lastDirect_);
        if (turn.cursor->request || awaitsStray(turn.cursor->plan.id)) continue;
        const Time at = std::max(turn.due, turn.cursor->fingerUntil);
        const Time judged = std::max(at, lastDirect_);
        if (usesFinger(*turn.cursor, at) || !mayClick(cursor, judged)) continue;
        if (mayClick(*turn.cursor, judged)) consider(at);
    }
    return next;
}

std::vector<DirectClick> Planner::planDirect(Time now) {
    lastDirect_ = now;
    deliverWakes(now);
    expireRequests(now);
    std::vector<DirectClick> clicks;
    for (Progress& cursor : cursors_) {
        if (!cursor.due || cursor.request || *cursor.due >= now + kBatchWindow) continue;
        const Turn turn = turnOf(cursor, now);
        const Progress& clicker = *turn.cursor;
        if (clicker.request || turn.due >= now + kBatchWindow) continue;
        if (usesFinger(clicker, now) || awaitsStray(clicker.plan.id)) continue;
        // Appui en cours, qu'un toucher peut annuler.
        if (cursor.lastClickEnd >= now || clicker.lastClickEnd >= now) continue;
        const Time at = std::max(turn.due, now);
        if (mayClick(cursor, at) && mayClick(clicker, at)) clicks.push_back(ask(turn, cursor.beat, now));
    }
    return clicks;
}

DirectClick Planner::ask(const Turn& turn, Time beat, Time now) {
    Progress& cursor = *turn.cursor;
    const Millis wait = std::max(Millis{0}, std::chrono::ceil<Millis>(turn.due - now));
    const Time at = now + wait;
    cursor.request = Request{at, beat, at + kAnswerTimeout};
    cursor.lastClickStart = at;
    cursor.due.reset();
    // Ses appuis dans le geste en cours sont tous finis : une annulation n'y changera rien.
    std::erase_if(history_, [&](const Step& s) { return s.cursor.plan.id == cursor.plan.id; });
    return {cursor.plan.id, spotOf(cursor), wait};
}

void Planner::answerDirect(int cursorId, DirectResult result, Time now) {
    const auto isStray = [cursorId](const Stray& stray) { return stray.cursorId == cursorId; };
    if (std::erase_if(strays_, isStray) > 0) return;
    const Progress* cursor = find(cursorId);
    if (!cursor || !cursor->request) return;  // Réponse tardive.

    // L'heure exacte du clic est inconnue, mais il est passé quand la réponse arrive ; et une
    // réponse en avance sur l'heure prévue n'avance pas le clic.
    const Time clickEnd = std::max(now, cursor->request->at);
    apply(cursorId, [&](Progress& state) { settle(state, result, clickEnd); });
    if (result == DirectResult::NothingThere) return;
    if (const int target = cursor->plan.before; target != 0) {
        const Millis delay = draw(cursor->plan.linkDelay, cursor->plan.linkDelayUpTo);
        apply(cursorId, [](Progress& state) { state.served = true; });
        apply(target, [&](Progress& state) { hold(state, clickEnd, delay); });
    }
    for (const Progress& other : cursors_) {
        if (other.plan.before != cursorId) continue;
        apply(other.plan.id, [](Progress& state) { state.served = false; });
    }
    for (const Progress& follower : cursors_) {
        if (follower.plan.after != cursorId) continue;
        apply(follower.plan.id, [&](Progress& state) { wake(state, clickEnd); });
    }
}

void Planner::settle(Progress& cursor, DirectResult result, Time clickEnd) {
    const Request request = *std::exchange(cursor.request, std::nullopt);
    if (result == DirectResult::NothingThere) {
        cursor.fingerUntil = clickEnd + kFingerFallback;
        // Réglé « avant » un autre, il reste à l'heure de celui-ci.
        if (cursor.plan.before == 0) schedule(cursor, request.beat);
        return;
    }
    // Sans réponse, le clic peut encore avoir lieu un peu plus tard.
    const bool silent = result == DirectResult::NoAnswer;
    countClick(cursor, request.at, silent ? clickEnd + kSilencePause : clickEnd);
}

void Planner::expireRequests(Time now) {
    std::erase_if(strays_, [now](const Stray& stray) { return stray.deadline <= now; });
    for (const Progress& cursor : cursors_) {
        if (cursor.request && cursor.request->deadline <= now) {
            answerDirect(cursor.plan.id, DirectResult::NoAnswer, now);
        }
    }
}

void Planner::deliverWakes(Time now) {
    const auto due = [now](const Wake& wake) { return wake.clickEnd + kGestureLag <= now; };
    for (const Wake& event : wakes_) {
        if (!due(event)) continue;
        apply(event.follower, [&](Progress& follower) {
            if (follower.plan.after == event.leader) wake(follower, event.clickEnd + kGestureLag);
        });
    }
    std::erase_if(wakes_, due);
}

// Tant que l'ancienne demande n'a pas répondu, une nouvelle serait refusée par Platform, et les
// deux réponses se confondraient.
bool Planner::awaitsStray(int cursorId) const {
    return std::any_of(strays_.begin(), strays_.end(),
                       [cursorId](const Stray& stray) { return stray.cursorId == cursorId; });
}

void Planner::disown(const Progress& cursor) {
    if (cursor.request) strays_.push_back({cursor.plan.id, cursor.request->deadline});
}

}  // namespace helix
