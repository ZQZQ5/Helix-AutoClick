#include "ui/menu/general_page.h"

#include "ui/menu/cursor_page.h"
#include "ui/menu/number_page.h"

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
    const Config& config = state.config;
    const Strings& t = state.strings;
    std::vector<Row> rows;

    rows.push_back(section(t(Text::AllCursors)));
    addTimingRows(rows, state, navigator_, config.timing, true,
                  [](Config& next) { return &next.timing; });

    rows.push_back(section(t(Text::Cursors)));
    for (const Cursor& cursor : config.cursors) rows.push_back(cursorRow(cursor, state));
    Row add = button(t(Text::AddCursor), [this] { actions_.addCursor(); });
    add.enabled = config.cursors.size() < kMaxCursors;
    rows.push_back(std::move(add));

    rows.push_back(section(t(Text::Display)));
    rows.push_back(choice(t(Text::PanelSize), kSizes, config.panelSize,
                          [](Config& next, int size) { next.panelSize = size; }));
    rows.push_back(choice(t(Text::CursorSize), kSizes, config.cursorSize,
                          [](Config& next, int size) { next.cursorSize = size; }));
    rows.push_back(slider(t(Text::PanelOpacity), t.percent(config.panelOpacity),
                          {kMinOpacity, 100, 5}, config.panelOpacity,
                          [](Config& next, int percent) { next.panelOpacity = percent; }));
    rows.push_back(choice(
        t(Text::LanguageLabel), kLanguages, static_cast<int>(config.language),
        [](Config& next, int language) { next.language = static_cast<Language>(language); }));
    return rows;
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
