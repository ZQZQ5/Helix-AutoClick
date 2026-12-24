#pragma once

#include <string>
#include <vector>

#include "ui/menu/page.h"

namespace helix::menu {

// La première page : rythme commun, liste des curseurs, affichage.
class GeneralPage final : public Page {
public:
    GeneralPage(Navigator& navigator, Actions& actions)
        : navigator_(navigator), actions_(actions) {}

    std::string title(const UiState& state) const override {
        return state.strings(Text::Settings);
    }
    std::vector<Row> rows(const UiState& state) override;

private:
    Row cursorRow(const Cursor& cursor, const UiState& state);

    Navigator& navigator_;
    Actions& actions_;
};

}  // namespace helix::menu
