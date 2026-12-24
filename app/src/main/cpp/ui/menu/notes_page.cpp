#include "ui/menu/notes_page.h"

#include "core/changelog.h"

namespace helix::menu {

NotesPage::NotesPage(const Version& version)
    : version_(version), notes_(readNotes(notesOf(changelog(), version))) {}

std::string NotesPage::title(const UiState& state) const {
    return state.strings(Text::UpdateVersion, toString(version_));
}

std::vector<Row> NotesPage::rows(const UiState& state) {
    std::vector<Row> rows;
    for (const NoteLine& line : notes_) {
        switch (line.kind) {
            case NoteLine::Kind::Title: rows.push_back(section(line.text)); break;
            case NoteLine::Kind::Item: rows.push_back(note("• " + line.text)); break;
            case NoteLine::Kind::Text: rows.push_back(note(line.text)); break;
        }
    }
    if (rows.empty()) rows.push_back(note(state.strings(Text::NoNotes)));
    return rows;
}

}  // namespace helix::menu
