#include "ui/menu/clicker_page.h"

#include "ui/menu/cursor_page.h"
#include "ui/menu/number_page.h"
#include "ui/menu/profiles_page.h"

namespace helix::menu {
namespace {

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
    if (cursor.watch.active()) {
        return t(cursor.watch.seeksImage() ? Text::SummaryImage : Text::SummaryColor);
    }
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
    addYourFinger(rows, state);
    return rows;
}

void ClickerPage::addCursors(std::vector<Row>& rows, const UiState& state) {
    const Config& config = state.config;
    const Strings& t = state.strings;
    rows.push_back(section(t(Text::Cursors)));
    for (const Cursor& cursor : config.cursors) rows.push_back(cursorRow(cursor, state));
    Row add = button(t(Text::AddCursor), [this] { actions_.addCursor(); });
    add.enabled = config.cursors.size() < kMaxCursors;
    rows.push_back(std::move(add));
    if (state.canCapture) {
        Row image = button(t(Text::AddImage), [this] { actions_.addImageCursor(); });
        image.enabled = config.cursors.size() < kMaxCursors;
        rows.push_back(std::move(image));
    }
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
