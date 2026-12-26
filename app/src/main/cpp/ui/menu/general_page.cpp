#include "ui/menu/general_page.h"

#include "ui/menu/clicker_page.h"
#include "ui/menu/notes_page.h"
#include "ui/menu/tool_pages.h"

namespace helix::menu {
namespace {

const std::vector<std::string> kSizes{"S", "M", "L"};
// Chaque langue dans sa langue, dans l'ordre de l'énumération Language.
const std::vector<std::string> kLanguages{"Français", "English"};

}  // namespace

std::vector<Row> GeneralPage::rows(const UiState& state) {
    std::vector<Row> rows;
    if (state.update) addVersion(rows, state);
    addTools(rows, state);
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
        addSearch(rows, state);
        return;
    }
    const Text label = update.stage() == Stage::Downloading  ? Text::UpdateDownloading
                       : update.stage() == Stage::Installing ? Text::UpdateInstalling
                                                             : Text::NewVersion;
    rows.push_back(link(t(label), toString(update.release()->version),
                        [this] { actions_.showUpdate(); }));
}

void GeneralPage::addSearch(std::vector<Row>& rows, const UiState& state) {
    using Search = UpdateFlow::Search;
    const Strings& t = state.strings;
    const Search search = state.update->search();
    const std::string answer = search == Search::Running    ? t(Text::Searching)
                               : search == Search::UpToDate ? t(Text::UpToDate)
                               : search == Search::Failed   ? t(Text::SearchFailed)
                                                            : "";
    Row row = link(t(Text::SearchUpdate), answer, [this] { actions_.searchUpdate(); });
    row.refreshes = true;
    row.enabled = search != Search::Running;
    rows.push_back(std::move(row));
    if (search == Search::Failed) rows.push_back(note(t(Text::SearchFailedNote)));
}

void GeneralPage::addTools(std::vector<Row>& rows, const UiState& state) {
    const Strings& t = state.strings;
    // `usable` : sur un Android trop ancien, il n'y a rien à allumer, et la page dit pourquoi.
    const auto add = [&](Tool tool, bool usable, auto page) {
        Action open = [this, page] { navigator_.push(page()); };
        rows.push_back(usable ? switchLink(
                                    t(nameOf(tool)), state.config.tools.uses(tool),
                                    [tool](Config& next, int on) { next.tools[tool] = on != 0; },
                                    std::move(open))
                              : link(t(nameOf(tool)), "", std::move(open)));
    };
    rows.push_back(section(t(Text::Tools)));
    add(Tool::Clicker, true, [this]() -> std::unique_ptr<Page> {
        return std::make_unique<ClickerPage>(navigator_, actions_);
    });
    add(Tool::Recorder, state.canRecord,
        []() -> std::unique_ptr<Page> { return std::make_unique<RecorderPage>(); });
    add(Tool::Capture, state.canCapture,
        []() -> std::unique_ptr<Page> { return std::make_unique<CapturePage>(); });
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

}  // namespace helix::menu
