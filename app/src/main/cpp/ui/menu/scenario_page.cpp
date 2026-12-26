#include "ui/menu/scenario_page.h"

#include <algorithm>
#include <utility>

#include "ui/menu/condition_rows.h"
#include "ui/menu/cursor_page.h"
#include "ui/menu/number_page.h"

namespace helix::menu {
namespace {

// Modifie ce scénario dans la configuration reçue ; sans effet s'il a disparu entre-temps.
template <class Change>
auto onScenario(int id, Change change) {
    return [id, change](Config& next, auto... value) {
        if (Scenario* scenario = next.findScenario(id)) change(*scenario, value...);
    };
}

template <class Change>
auto onStep(int id, std::size_t index, Change change) {
    return onScenario(id, [index, change](Scenario& scenario, auto... value) {
        if (index < scenario.steps.size()) change(scenario.steps[index], value...);
    });
}

// Échange un élément avec son voisin ; faux s'il est déjà au bout.
template <class Item>
bool shift(std::vector<Item>& items, std::size_t index, int by) {
    const auto to = static_cast<std::ptrdiff_t>(index) + by;
    if (index >= items.size() || to < 0 || to >= static_cast<std::ptrdiff_t>(items.size())) return false;
    std::swap(items[index], items[static_cast<std::size_t>(to)]);
    return true;
}

std::string nameOf(const Step& step, const UiState& state) {
    const Strings& t = state.strings;
    switch (step.kind) {
        case StepKind::ClickTarget: return t(Text::StepClickTarget);
        case StepKind::Cursor: return t(Text::CursorNumber, std::to_string(state.config.numberOf(step.cursor)));
        case StepKind::Wait: return t(Text::StepWait);
        case StepKind::Screenshot: return t(Text::Capture);
        case StepKind::Notify: return t(Text::StepNotify);
        case StepKind::Stop: return t(Text::StepStop);
    }
    return {};
}

}  // namespace

std::string summaryOf(const Scenario& scenario, const UiState& state) {
    const Strings& t = state.strings;
    if (!scenario.enabled) return t(Text::SummaryOff);
    if (scenario.steps.empty()) return t(Text::SummaryEmpty);
    if (scenario.conditions.empty()) return t(Text::SummaryAlways);
    const std::string first = summaryOf(scenario.conditions.front(), state);
    const std::size_t others = scenario.conditions.size() - 1;
    return others == 0 ? first : first + " +" + std::to_string(others);
}

// ---- Le scénario ----

std::vector<Row> ScenarioPage::rows(const UiState& state) {
    const Scenario& scenario = *state.config.findScenario(id_);
    const Strings& t = state.strings;
    std::vector<Row> rows;
    rows.push_back(toggle(t(Text::CursorEnabled), scenario.enabled,
                          onScenario(id_, [](Scenario& s, int on) { s.enabled = on != 0; })));
    addConditions(rows, scenario, state);
    addSteps(rows, scenario, state);
    addAfter(rows, scenario, state);
    rows.push_back(dangerButton(t(Text::DeleteScenario), t(Text::DeleteAgain), [this, &state] {
        navigator_.edit(state, [id = id_](Config& next) { next.removeScenario(id); }, true);
    }));
    return rows;
}

void ScenarioPage::addConditions(std::vector<Row>& rows, const Scenario& scenario, const UiState& state) {
    const Strings& t = state.strings;
    rows.push_back(section(t(Text::ScenarioIf)));
    if (!state.canCapture) {
        rows.push_back(note(t(Text::ColorNeedsNewerAndroid)));
        return;
    }
    if (scenario.conditions.empty()) rows.push_back(note(t(Text::NoCondition)));
    for (std::size_t i = 0; i < scenario.conditions.size(); ++i) {
        const ScreenCondition& condition = scenario.conditions[i];
        const std::size_t rule = condition.rule == ScreenRule::IsNot ? 1 : 0;
        Row row = link(summaryOf(condition, state), ruleNames(condition, state)[rule],
                       [this, index = static_cast<int>(i)] {
                           navigator_.push(std::make_unique<ConditionPage>(navigator_, actions_,
                                                                           ConditionRef{0, id_, index}));
                       });
        if (condition.target == Target::Color) row.swatch = condition.rgb;
        rows.push_back(std::move(row));
    }
    if (scenario.conditions.size() > 1) {
        rows.push_back(choice(t(Text::MatchLabel), {t(Text::MatchAll), t(Text::MatchAny)},
                              static_cast<int>(scenario.match), onScenario(id_, [](Scenario& s, int match) {
                                  s.match = static_cast<MatchKind>(match);
                              })));
    }
    if (scenario.conditions.size() < kMaxConditions) {
        const ConditionRef added{0, id_, ConditionRef::kNew};
        rows.push_back(shortcuts(t(Text::AddCondition),
                                 {{t(Text::TargetText), [this, added] { actions_.chooseText(added); }},
                                  {t(Text::TargetImage), [this, added] { actions_.chooseImage(added); }},
                                  {t(Text::TargetColor), [this, added] { actions_.openColorPicker(added); }}}));
    }
    if (!scenario.conditions.empty()) {
        rows.push_back(button(t(Text::TestWatch), [this] { actions_.testScenario(id_); }));
    }
}

void ScenarioPage::addSteps(std::vector<Row>& rows, const Scenario& scenario, const UiState& state) {
    const Strings& t = state.strings;
    rows.push_back(section(t(Text::ScenarioThen)));
    if (scenario.steps.empty()) rows.push_back(note(t(Text::NoStep)));
    for (std::size_t i = 0; i < scenario.steps.size(); ++i) {
        rows.push_back(stepRow(scenario.steps[i], i, state));
    }
    if (scenario.steps.size() < kMaxSteps) addNewStep(rows, scenario, state);
}

Row ScenarioPage::stepRow(const Step& step, std::size_t index, const UiState& state) {
    const Strings& t = state.strings;
    std::string value;
    if (step.kind == StepKind::Wait) value = t.duration(step.wait);
    if (step.kind == StepKind::Cursor) {
        const Cursor* cursor = state.config.find(step.cursor);
        if (!cursor || !cursor->enabled) {
            value = t(Text::SummaryOff);
        } else if (cursor->watch.active()) {
            value = summaryOf(cursor->watch, state);
        } else {
            value = t(cursor->swipes() ? Text::MotionSwipe : Text::MotionTap);
        }
    }
    if (step.clicks() && step.times > 1) value += (value.empty() ? "×" : " ×") + t.count(step.times);
    return link(std::to_string(index + 1) + ". " + nameOf(step, state), value, [this, index] {
        navigator_.push(std::make_unique<StepPage>(navigator_, actions_, id_, index));
    });
}

void ScenarioPage::addNewStep(std::vector<Row>& rows, const Scenario& scenario, const UiState& state) {
    const Strings& t = state.strings;
    // `state` ne survit pas à cet appel : chaque case passe par la configuration du moment.
    const auto append = [this, &state](Step step) {
        return [this, &state, step] {
            navigator_.edit(state, [id = id_, step](Config& next) { next.addStep(id, step); }, true);
        };
    };
    std::vector<Shortcut> all;
    const bool hasTarget = scenario.target() >= 0;
    if (hasTarget) all.push_back({t(Text::StepClickTarget), append({StepKind::ClickTarget})});
    if (state.canCapture && state.config.cursors.size() < kMaxCursors) {
        const ConditionRef added{ConditionRef::kNew, id_, 0};
        all.push_back({t(Text::StepPlace), [this] { actions_.choosePlace(id_); }});
        all.push_back({t(Text::StepText), [this, added] { actions_.chooseText(added); }});
        all.push_back({t(Text::StepImage), [this, added] { actions_.chooseImage(added); }});
    }
    all.push_back({t(Text::StepCursor), [this] {
                       navigator_.push(std::make_unique<PickCursorPage>(navigator_, id_));
                   }});
    all.push_back({t(Text::StepWait), append({StepKind::Wait})});
    if (state.canCapture) all.push_back({t(Text::Capture), append({StepKind::Screenshot})});
    all.push_back({t(Text::StepNotify), append({StepKind::Notify})});
    all.push_back({t(Text::StepStop), append({StepKind::Stop})});
    rows.push_back(shortcuts(t(Text::AddStep), std::move(all)));
}

void ScenarioPage::addAfter(std::vector<Row>& rows, const Scenario& scenario, const UiState& state) {
    const Strings& t = state.strings;
    rows.push_back(section(t(Text::ScenarioAfter)));
    rows.push_back(choice(t(Text::AgainLabel), {t(Text::AgainWhile), t(Text::AgainEach)},
                          scenario.eachTime ? 1 : 0,
                          onScenario(id_, [](Scenario& s, int each) { s.eachTime = each != 0; })));
    rows.push_back(numberRow(
        state, navigator_, t.duration(scenario.rest),
        {Text::RestLabel, Text::HintRest, kAllUnits, scenario.rest, kMaxDurationMs,
         onScenario(id_, [](Scenario& s, Duration rest) { s.rest = rest; })}));
    rows.push_back(numberRow(
        state, navigator_, scenario.limit == 0 ? std::string(t(Text::Unlimited)) : t.count(scenario.limit),
        {Text::RunLimit, Text::HintRunLimit, {}, {scenario.limit, Unit::Milliseconds}, kMaxClickLimit,
         onScenario(id_, [](Scenario& s, Duration limit) { s.limit = limit.ms; }), false}));
    if (state.config.scenarios.size() < 2) return;
    const auto move = [this, &state](int by) {
        return [this, &state, by] {
            navigator_.edit(state, [id = id_, by](Config& next) {
                const int number = next.numberOfScenario(id);
                if (number > 0) shift(next.scenarios, static_cast<std::size_t>(number - 1), by);
            }, true);
        };
    };
    rows.push_back(shortcuts(t(Text::Priority), {{t(Text::MoveUp), move(-1)}, {t(Text::MoveDown), move(1)}}));
}

// ---- Une condition ----

std::string ConditionPage::title(const UiState& state) const {
    const ScreenCondition* condition = state.config.find(ref_);
    const Strings& t = state.strings;
    if (!condition || condition->target == Target::Color) return t(Text::SummaryColor);
    if (condition->target == Target::Image) return t(Text::SummaryImage);
    return t(condition->readsNumber ? Text::SummaryNumber : Text::SummaryText);
}

std::vector<Row> ConditionPage::rows(const UiState& state) {
    const ScreenCondition& condition = *state.config.find(ref_);
    const Strings& t = state.strings;
    std::vector<Row> rows;
    rows.push_back(choice(t(Text::ConditionRule), ruleNames(condition, state),
                          condition.rule == ScreenRule::IsNot ? 1 : 0, [ref = ref_](Config& next, int gone) {
                              if (ScreenCondition* c = next.find(ref)) {
                                  c->rule = gone ? ScreenRule::IsNot : ScreenRule::Is;
                              }
                          }));
    addTargetRows(rows, state, navigator_, actions_, ref_);
    rows.push_back(dangerButton(t(Text::DeleteCondition), t(Text::DeleteAgain), [this, &state] {
        navigator_.edit(state, onScenario(ref_.scenario, [index = ref_.index](Scenario& s) {
            if (index < static_cast<int>(s.conditions.size())) s.conditions.erase(s.conditions.begin() + index);
        }), true);
        navigator_.pop();
    }));
    return rows;
}

// ---- Une action ----

std::vector<Row> PickCursorPage::rows(const UiState& state) {
    std::vector<Row> rows;
    for (const Cursor& cursor : state.config.cursors) {
        Row row = link(state.strings(Text::CursorNumber, std::to_string(state.config.numberOf(cursor.id))), "",
                       [this, &state, id = cursor.id] {
                           navigator_.edit(state, [this, id](Config& next) {
                               next.addStep(scenario_, {StepKind::Cursor, id, 1, kDefaultPatience});
                           }, true);
                           navigator_.pop();
                       });
        row.mark = markOf(cursor, state.config);
        rows.push_back(std::move(row));
    }
    rows.push_back(note(state.strings(Text::PickCursorNote)));
    return rows;
}

const Step* StepPage::find(const Setup& setup) const {
    const Scenario* scenario = setup.findScenario(scenario_);
    return scenario && index_ < scenario->steps.size() ? &scenario->steps[index_] : nullptr;
}

std::string StepPage::title(const UiState& state) const {
    const Step* step = find(state.config);
    return step ? std::to_string(index_ + 1) + ". " + nameOf(*step, state) : std::string();
}

std::vector<Row> StepPage::rows(const UiState& state) {
    const Step& step = *find(state.config);
    const Strings& t = state.strings;
    std::vector<Row> rows;
    if (step.kind == StepKind::Cursor) addCursor(rows, step, state);
    if (step.kind == StepKind::ClickTarget) rows.push_back(note(t(Text::ClickTargetNote)));
    if (step.kind == StepKind::Screenshot) rows.push_back(note(t(Text::ScreenshotNote)));
    if (step.kind == StepKind::Notify) rows.push_back(note(t(Text::NotifyNote)));
    if (step.kind == StepKind::Stop) rows.push_back(note(t(Text::StopNote)));
    if (step.clicks()) {
        rows.push_back(numberRow(
            state, navigator_, t.count(step.times),
            {Text::ClickCount, Text::HintStepTimes, {}, {step.times, Unit::Milliseconds}, kMaxClickLimit,
             onStep(scenario_, index_,
                    [](Step& s, Duration times) { s.times = std::max<std::int64_t>(1, times.ms); })}));
    }
    if (step.kind == StepKind::Wait) {
        rows.push_back(numberRow(state, navigator_, t.duration(step.wait),
                                 {Text::StepWait, Text::HintStepWait, kAllUnits, step.wait, kMaxDurationMs,
                                  onStep(scenario_, index_, [](Step& s, Duration wait) { s.wait = wait; })}));
    }

    const std::size_t count = state.config.findScenario(scenario_)->steps.size();
    if (count > 1) {
        const auto move = [this, &state](int by) {
            return [this, &state, by] {
                bool moved = false;
                navigator_.edit(state, onScenario(scenario_, [&](Scenario& s) {
                    moved = shift(s.steps, index_, by);
                }), true);
                if (moved) index_ = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(index_) + by);
            };
        };
        rows.push_back(shortcuts(t(Text::OrderLabel), {{t(Text::MoveUp), move(-1)}, {t(Text::MoveDown), move(1)}}));
    }
    rows.push_back(dangerButton(t(Text::DeleteStep), t(Text::DeleteAgain), [this, &state] {
        navigator_.edit(state, onScenario(scenario_, [index = index_](Scenario& s) {
            if (index < s.steps.size()) s.steps.erase(s.steps.begin() + static_cast<std::ptrdiff_t>(index));
        }), true);
        navigator_.pop();
    }));
    return rows;
}

void StepPage::addCursor(std::vector<Row>& rows, const Step& step, const UiState& state) {
    const Strings& t = state.strings;
    const Cursor* cursor = state.config.find(step.cursor);
    if (!cursor) return;
    rows.push_back(link(t(Text::CursorSettings), "", [this, id = step.cursor] {
        navigator_.push(std::make_unique<CursorPage>(navigator_, actions_, id));
    }));
    if (!cursor->watch.active()) {
        rows.push_back(note(t(Text::StepCursorNote)));
        return;
    }
    rows.push_back(numberRow(state, navigator_,
                             step.wait.ms == 0 ? std::string(t(Text::Unlimited)) : t.duration(step.wait),
                             {Text::Patience, Text::HintPatience, kAllUnits, step.wait, kMaxDurationMs,
                              onStep(scenario_, index_, [](Step& s, Duration wait) { s.wait = wait; })}));
    rows.push_back(note(t(Text::PatienceNote)));
}

}  // namespace helix::menu
