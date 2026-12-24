#include "ui/menu/general_page.h"

#include "ui/menu/cursor_page.h"
#include "ui/menu/notes_page.h"
#include "ui/menu/number_page.h"
#include "ui/menu/profiles_page.h"

namespace helix::menu {
namespace {

const std::vector<std::string> kSizes{"S", "M", "L"};
// Chaque langue dans sa langue, dans l'ordre de l'énumération Language.
const std::vector<std::string> kLanguages{"Français", "English"};

// Ce qu'un curseur a de particulier, en deux mots.
std::string summary(const Cursor& cursor, const UiState& state) {
    const Config& config = state.config;
    const Strings& t = state.strings;
    if (!cursor.enabled) return t(Text::SummaryOff);
    const int leader =
        cursor.trigger == Trigger::AfterCursor ? config.numberOf(cursor.afterCursor) : 0;
    if (leader > 0) {
        const bool active = config.find(cursor.afterCursor)->enabled;
        return t(active ? Text::SummaryAfter : Text::SummaryLeaderOff, std::to_string(leader));
    }
    if (cursor.color.rule != ColorRule::Off) return t(Text::SummaryColor);
    const Timing& timing = config.timingOf(cursor);
    return t.wait(timing.interval, timing.intervalSpread);
}

}  // namespace

std::vector<Row> GeneralPage::rows(const UiState& state) {
    std::vector<Row> rows;
    if (state.update) addVersion(rows, state);
    rows.push_back(link(state.strings(Text::Configuration),
                        nameOf(*state.config.findProfile(state.config.activeProfile), state),
                        [this] {
                            navigator_.push(std::make_unique<ProfilesPage>(navigator_, actions_));
                        }));
    rows.push_back(section(state.strings(Text::AllCursors)));
    addTimingRows(rows, state, navigator_, state.config.timing, true, true,
                  [](Config& next) { return &next.timing; });
    addCursors(rows, state);
    addYourFinger(rows, state);
    addDisplay(rows, state);
    if (state.update) addUpdates(rows, state);
    return rows;
}

void GeneralPage::addVersion(std::vector<Row>& rows, const UiState& state) {
    using Stage = UpdateFlow::Stage;
    const Strings& t = state.strings;
    const UpdateFlow& update = *state.update;
    if (!update.pending()) {
        rows.push_back(link(t(Text::UpdateVersion, toString(update.current())), t(Text::WhatsNew),
                            [this, version = update.current()] {
                                navigator_.push(std::make_unique<NotesPage>(version));
                            }));
        return;
    }
    const Text label = update.stage() == Stage::Downloading  ? Text::UpdateDownloading
                       : update.stage() == Stage::Installing ? Text::UpdateInstalling
                                                             : Text::NewVersion;
    rows.push_back(link(t(label), toString(update.release()->version),
                        [this] { actions_.showUpdate(); }));
}

void GeneralPage::addCursors(std::vector<Row>& rows, const UiState& state) {
    const Config& config = state.config;
    const Strings& t = state.strings;
    rows.push_back(section(t(Text::Cursors)));
    for (const Cursor& cursor : config.cursors) rows.push_back(cursorRow(cursor, state));
    Row add = button(t(Text::AddCursor), [this] { actions_.addCursor(); });
    add.enabled = config.cursors.size() < kMaxCursors;
    rows.push_back(std::move(add));
}

void GeneralPage::addYourFinger(std::vector<Row>& rows, const UiState& state) {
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

void GeneralPage::addDisplay(std::vector<Row>& rows, const UiState& state) {
    const Config& config = state.config;
    const Strings& t = state.strings;
    rows.push_back(section(t(Text::Display)));
    rows.push_back(choice(t(Text::PanelSize), kSizes, config.panelSize,
                          [](Config& next, int size) { next.panelSize = size; }));
    rows.push_back(choice(t(Text::CursorSize), kSizes, config.cursorSize,
                          [](Config& next, int size) { next.cursorSize = size; }));
    rows.push_back(slider(t(Text::PanelOpacity), t.percent(config.panelOpacity),
                          {kMinOpacity, 100, 5}, config.panelOpacity,
                          [](Config& next, int percent) { next.panelOpacity = percent; }));
    rows.push_back(toggle(t(Text::KeepAwake), config.keepAwake,
                          [](Config& next, int on) { next.keepAwake = on != 0; }));
    if (config.keepAwake) rows.push_back(note(t(Text::KeepAwakeNote)));
    rows.push_back(choice(
        t(Text::LanguageLabel), kLanguages, static_cast<int>(config.language),
        [](Config& next, int language) { next.language = static_cast<Language>(language); }));
}

void GeneralPage::addUpdates(std::vector<Row>& rows, const UiState& state) {
    const Strings& t = state.strings;
    rows.push_back(section(t(Text::Updates)));
    rows.push_back(toggle(t(Text::CheckUpdates), state.config.checkUpdates,
                          [](Config& next, int on) { next.checkUpdates = on != 0; }));
    rows.push_back(note(t(Text::CheckUpdatesNote)));
}

Row GeneralPage::cursorRow(const Cursor& cursor, const UiState& state) {
    const std::string number = std::to_string(state.config.numberOf(cursor.id));
    Row row = link(state.strings(Text::CursorNumber, number), summary(cursor, state),
                   [this, id = cursor.id] {
                       navigator_.push(std::make_unique<CursorPage>(navigator_, actions_, id));
                   });
    row.mark = markOf(cursor, state.config);
    return row;
}

}  // namespace helix::menu
