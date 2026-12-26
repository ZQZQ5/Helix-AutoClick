#include "engine/click_plan.h"

#include <algorithm>
#include <set>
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

CursorPlan planOf(const Config& config, const Cursor& cursor, Size screen) {
    const Timing& timing = config.timingOf(cursor);
    CursorPlan entry;
    entry.id = cursor.id;
    entry.at = onScreen(cursor, screen);
    std::tie(entry.interval, entry.intervalUpTo) =
        bounds(timing.interval, timing.intervalSpread);
    entry.press = Millis{timing.press.ms};
    entry.limit = timing.clickLimit;
    entry.after = cursor.trigger == Trigger::After ? cursor.linkedTo : 0;
    entry.before = cursor.trigger == Trigger::Before ? cursor.linkedTo : 0;
    std::tie(entry.linkDelay, entry.linkDelayUpTo) =
        bounds(cursor.linkDelay, cursor.linkSpread);
    entry.watch = cursor.watch;
    entry.method = cursor.method;
    if (cursor.swipes()) {
        entry.method = ClickMethod::Finger;  // Un bouton ne sait pas glisser.
        // Au-delà de la limite d'Android, le mouvement passe avant les attentes.
        const std::int64_t moving = std::clamp(cursor.swipeTime.ms, kMinSwipeMs, kMaxPressMs);
        const std::int64_t before = std::min(cursor.holdStart.ms, kMaxPressMs - moving);
        const std::int64_t after = std::min(cursor.holdEnd.ms, kMaxPressMs - moving - before);
        entry.press = Millis{before + moving + after};
        entry.swipe = Swipe{swipeEnd(cursor, screen), Millis{before}, Millis{after}};
    }
    return entry;
}

}  // namespace

Millis pressOf(const CursorPlan& plan) {
    constexpr Millis kMaxAutoPress{40};
    if (plan.press > Millis{0}) return std::min(plan.press, kMaxGestureLength);
    return std::clamp(plan.interval / 2, Millis{1}, kMaxAutoPress);
}

Point onScreen(const Cursor& cursor, Size screen) { return pixel(cursor.position, screen); }

Point swipeEnd(const Cursor& cursor, Size screen) { return pixel(cursor.swipeTo(), screen); }

int conditionId(int scenario, int index) {
    return -(scenario * static_cast<int>(kMaxConditions) + index + 1);
}

ClickPlan makePlan(const Config& config, Size screen) {
    ClickPlan plan;
    for (const Cursor& cursor : config.cursors) {
        if (cursor.enabled && cursor.trigger != Trigger::Scenario) plan.push_back(planOf(config, cursor, screen));
    }
    return plan;
}

ClickPlan looksOf(const Scenario& scenario, Size screen) {
    ClickPlan plan;
    for (std::size_t i = 0; i < scenario.conditions.size(); ++i) {
        CursorPlan& looks = plan.emplace_back();
        looks.id = conditionId(scenario.id, static_cast<int>(i));
        looks.watch = scenario.conditions[i];
        looks.at = pixel(looks.watch.spot, screen);
        looks.onlyLooks = true;
    }
    return plan;
}

bool readsText(const ClickPlan& plan) {
    return std::any_of(plan.begin(), plan.end(), [](const CursorPlan& c) { return c.watch.seeksText(); });
}

ScenarioPlans makeScenarios(const Config& config, Size screen) {
    ScenarioPlans plans;
    for (const Scenario& scenario : config.scenarios) {
        if (!scenario.enabled) continue;
        ScenarioPlan plan;
        plan.id = scenario.id;
        plan.match = scenario.match;
        plan.eachTime = scenario.eachTime;
        plan.rest = Millis{scenario.rest.ms};
        plan.limit = scenario.limit;
        const int target = scenario.target();
        for (const Step& step : scenario.steps) {
            StepPlan entry{step.kind, {}, step.times, Millis{step.wait.ms}};
            if (step.kind == StepKind::Cursor) {
                const Cursor* cursor = config.find(step.cursor);
                if (!cursor || !cursor->enabled) continue;
                entry.cursor = planOf(config, *cursor, screen);
            }
            if (step.kind == StepKind::ClickTarget && target < 0) continue;
            plan.steps.push_back(std::move(entry));
        }
        if (plan.steps.empty()) continue;
        const bool clicksTarget = std::any_of(plan.steps.begin(), plan.steps.end(), [](const StepPlan& step) {
            return step.kind == StepKind::ClickTarget;
        });
        plan.conditions = looksOf(scenario, screen);
        for (CursorPlan& looks : plan.conditions) looks.onlyLooks = !clicksTarget;
        plans.push_back(std::move(plan));
    }
    return plans;
}

ClickPlan watchedBy(const ClickPlan& plan, const ScenarioPlans& scenarios) {
    ClickPlan watched = plan;
    std::set<int> known;
    for (const ScenarioPlan& scenario : scenarios) {
        watched.insert(watched.end(), scenario.conditions.begin(), scenario.conditions.end());
        for (const StepPlan& step : scenario.steps) {
            // Un curseur peut servir plusieurs fois.
            if (step.cursor.watch.active() && known.insert(step.cursor.id).second) watched.push_back(step.cursor);
        }
    }
    return watched;
}

}  // namespace helix
