#include "ui/menu/clicker_page.h"

#include "ui/menu/condition_rows.h"
#include "ui/menu/cursor_page.h"
#include "ui/menu/number_page.h"
#include "ui/menu/profiles_page.h"
#include "ui/menu/scenario_page.h"

namespace helix::menu {
namespace {

// Ce qu'un curseur a de particulier, en deux mots.
std::string summary(const Cursor& cursor, const UiState& state) {
    const Config& config = state.config;
    const Strings& t = state.strings;
    if (!cursor.enabled) return t(Text::SummaryOff);
    if (cursor.trigger == Trigger::Scenario) {
        const int number = config.numberOfScenario(config.scenarioOf(cursor.id));
        return number > 0 ? t(Text::ScenarioNumber, std::to_string(number)) : t(Text::SummaryNoScenario);
    }
    const int leader = cursor.linked() ? config.numberOf(cursor.linkedTo) : 0;
    if (leader > 0) {
        const bool active = config.find(cursor.linkedTo)->enabled;
        const Text how = cursor.trigger == Trigger::Before ? Text::SummaryBefore : Text::SummaryAfter;
        return t(active ? how : Text::SummaryLeaderOff, std::to_string(leader));
    }
    if (cursor.watch.active()) return summaryOf(cursor.watch, state);
    const Timing& timing = config.timingOf(cursor);
    return t.wait(timing.interval, timing.intervalSpread);
}

}  // namespace

std::vector<Row> ClickerPage::rows(const UiState& state) {
    const Strings& t = state.strings;
    std::vector<Row> rows;
    rows.push_back(toggle(t(Text::UseTool), state.config.tools.clicker,
                          [](Config& next, int on) { next.tools.clicker = on != 0; }));
    if (!state.config.tools.clicker) rows.push_back(note(t(Text::ClickerOffNote)));
    rows.push_back(link(t(Text::Configuration),
                        nameOf(*state.config.findProfile(state.config.activeProfile), state),
                        [this] {
                            navigator_.push(std::make_unique<ProfilesPage>(navigator_, actions_));
                        }));
    rows.push_back(section(t(Text::AllCursors)));
    addTimingRows(rows, state, navigator_, state.config.timing, true, true,
                  [](Config& next) { return &next.timing; });
    addCursors(rows, state);
    addScenarios(rows, state);
    addYourFinger(rows, state);
    return rows;
}

void ClickerPage::addCursors(std::vector<Row>& rows, const UiState& state) {
    const Config& config = state.config;
    const Strings& t = state.strings;
    rows.push_back(section(t(Text::Cursors)));
    for (const Cursor& cursor : config.cursors) rows.push_back(cursorRow(cursor, state));
    const auto add = [&](Text label, Action action) {
        Row row = button(t(label), std::move(action));
        row.enabled = config.cursors.size() < kMaxCursors;
        rows.push_back(std::move(row));
    };
    add(Text::AddCursor, [this] { actions_.addCursor(); });
    if (!state.canCapture) return;
    const ConditionRef added = ConditionRef::ofCursor(ConditionRef::kNew);
    add(Text::AddImage, [this, added] { actions_.chooseImage(added); });
    add(Text::AddText, [this, added] { actions_.chooseText(added); });
}

void ClickerPage::addScenarios(std::vector<Row>& rows, const UiState& state) {
    const Config& config = state.config;
    const Strings& t = state.strings;
    const auto open = [this](int id) {
        navigator_.push(std::make_unique<ScenarioPage>(navigator_, actions_, id));
    };
    rows.push_back(section(t(Text::Scenarios)));
    rows.push_back(note(t(Text::ScenariosNote)));
    for (const Scenario& scenario : config.scenarios) {
        rows.push_back(link(t(Text::ScenarioNumber, std::to_string(config.numberOfScenario(scenario.id))),
                            summaryOf(scenario, state), [open, id = scenario.id] { open(id); }));
    }
    if (!config.scenarios.empty()) {
        rows.push_back(toggle(t(Text::OnlyScenarios), config.onlyScenarios,
                              [](Config& next, int on) { next.onlyScenarios = on != 0; }));
    }
    Row add = button(t(Text::AddScenario), [this, &state, open] {
        int id = 0;
        navigator_.edit(state, [&id](Config& next) {
            if (const Scenario* added = next.addScenario()) id = added->id;
        }, true);
        if (id != 0) open(id);
    });
    add.enabled = config.scenarios.size() < kMaxScenarios;
    rows.push_back(std::move(add));
}

void ClickerPage::addYourFinger(std::vector<Row>& rows, const UiState& state) {
    const Config& config = state.config;
    const Strings& t = state.strings;
    rows.push_back(section(t(Text::YourFinger)));
    rows.push_back(toggle(t(Text::PauseOnTouch), config.pauseOnTouch,
                          [](Config& next, int on) { next.pauseOnTouch = on != 0; }));
    if (!config.pauseOnTouch) return;
    rows.push_back(numberRow(
        state, navigator_, t.duration(config.resumeAfter),
        {Text::ResumeAfter, Text::HintResume, kAllUnits, config.resumeAfter, kMaxDurationMs,
         [](Config& next, Duration delay) { next.resumeAfter = delay; }}));
    rows.push_back(note(t(Text::PauseNote)));
}

Row ClickerPage::cursorRow(const Cursor& cursor, const UiState& state) {
    const std::string number = std::to_string(state.config.numberOf(cursor.id));
    Row row = link(state.strings(Text::CursorNumber, number), summary(cursor, state),
                   [this, id = cursor.id] {
                       navigator_.push(std::make_unique<CursorPage>(navigator_, actions_, id));
                   });
    row.mark = markOf(cursor, state.config);
    return row;
}

}  // namespace helix::menu
