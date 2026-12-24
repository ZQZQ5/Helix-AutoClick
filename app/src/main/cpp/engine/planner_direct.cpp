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
// Android joue un geste un peu après l'heure prévue : un suiveur direct, sans cette marge,
// cliquerait avant que le doigt suivi soit levé.
constexpr Millis kGestureLag{13};

}  // namespace

std::optional<Planner::Time> Planner::nextDirectDue() const {
    std::optional<Time> next;
    const auto consider = [&next](Time at) { next = next ? std::min(*next, at) : at; };
    for (const Wake& wake : wakes_) consider(wake.clickEnd + kGestureLag);
    for (const Stray& stray : strays_) consider(stray.deadline);
    for (const Progress& cursor : cursors_) {
        if (cursor.request) consider(cursor.request->deadline);
        if (cursor.request || !cursor.due || awaitsStray(cursor.plan.id)) continue;
        const Time at = std::max(*cursor.due, cursor.fingerUntil);
        if (!usesFinger(cursor, at) && mayClick(cursor, std::max(at, lastDirect_))) consider(at);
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
        if (usesFinger(cursor, now) || awaitsStray(cursor.plan.id)) continue;
        if (cursor.lastClickEnd >= now) continue;  // Appui en cours, qu'un toucher peut annuler.
        if (mayClick(cursor, std::max(*cursor.due, now))) clicks.push_back(ask(cursor, now));
    }
    return clicks;
}

DirectClick Planner::ask(Progress& cursor, Time now) {
    const Millis wait = std::max(Millis{0}, std::chrono::ceil<Millis>(*cursor.due - now));
    const Time at = now + wait;
    cursor.request = Request{at, cursor.beat, cursor.delay, at + kAnswerTimeout};
    cursor.lastClickStart = at;
    cursor.due.reset();
    // Ses appuis dans le geste en cours sont tous finis : une annulation n'y changera rien.
    std::erase_if(history_, [&](const Step& s) { return s.cursor.plan.id == cursor.plan.id; });
    return {cursor.plan.id, cursor.plan.at, wait};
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
    for (const Progress& follower : cursors_) {
        if (follower.plan.after != cursorId) continue;
        apply(follower.plan.id, [&](Progress& state) { wake(state, clickEnd); });
    }
}

void Planner::settle(Progress& cursor, DirectResult result, Time clickEnd) {
    const Request request = *std::exchange(cursor.request, std::nullopt);
    if (result == DirectResult::NothingThere) {
        cursor.fingerUntil = clickEnd + kFingerFallback;
        cursor.delay = request.delay;
        schedule(cursor, request.beat);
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
