#include "engine/click_plan.h"

#include <tuple>

namespace helix {
namespace {

// Bornes dans l'ordre ; égales quand l'attente est fixe.
std::pair<Millis, Millis> bounds(const Duration& wait, const Spread& spread) {
    const std::int64_t other = spread.on ? spread.upTo.ms : wait.ms;
    return {Millis{std::min(wait.ms, other)}, Millis{std::max(wait.ms, other)}};
}

Point pixel(Point fraction, Size screen) {
    return {clampSafe(fraction.x * screen.w, 0, screen.w - 1),
            clampSafe(fraction.y * screen.h, 0, screen.h - 1)};
}

}  // namespace

Point onScreen(const Cursor& cursor, Size screen) { return pixel(cursor.position, screen); }

Point swipeEnd(const Cursor& cursor, Size screen) { return pixel(cursor.swipeTo(), screen); }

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
        if (cursor.swipes()) {
            entry.method = ClickMethod::Finger;  // Un bouton ne sait pas glisser.
            entry.press = Millis{std::max(cursor.swipeTime.ms, kMinSwipeMs)};
            entry.to = swipeEnd(cursor, screen);
        }
    }
    return plan;
}

}  // namespace helix
