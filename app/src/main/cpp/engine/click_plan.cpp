#include "engine/click_plan.h"

#include <tuple>

namespace helix {
namespace {

// Bornes dans l'ordre ; égales quand l'attente est fixe.
std::pair<Millis, Millis> bounds(const Duration& wait, const Spread& spread) {
    const std::int64_t other = spread.on ? spread.upTo.ms : wait.ms;
    return {Millis{std::min(wait.ms, other)}, Millis{std::max(wait.ms, other)}};
}

}  // namespace

Point onScreen(const Cursor& cursor, Size screen) {
    return {clampSafe(cursor.position.x * screen.w, 0, screen.w - 1),
            clampSafe(cursor.position.y * screen.h, 0, screen.h - 1)};
}

ClickPlan makePlan(const Config& config, Size screen) {
    ClickPlan plan;
    for (const Cursor& cursor : config.cursors) {
        if (!cursor.enabled) continue;
        const Timing& timing = config.timingOf(cursor);
        CursorPlan& entry = plan.emplace_back();
        entry.id = cursor.id;
        entry.at = onScreen(cursor, screen);
        std::tie(entry.interval, entry.intervalUpTo) =
            bounds(timing.interval, timing.intervalSpread);
        entry.press = Millis{timing.press.ms};
        entry.limit = timing.clickLimit;
        entry.after = cursor.trigger == Trigger::AfterCursor ? cursor.afterCursor : 0;
        std::tie(entry.afterDelay, entry.afterDelayUpTo) =
            bounds(cursor.afterDelay, cursor.delaySpread);
        entry.color = cursor.color;
        entry.method = cursor.method;
    }
    return plan;
}

}  // namespace helix
