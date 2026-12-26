#pragma once

#include <string>
#include <vector>

#include "ui/menu/page.h"

namespace helix::menu {

// L'autoclick : config utilisée, rythme commun, liste des curseurs, pause au toucher.
class ClickerPage final : public Page {
public:
    ClickerPage(Navigator& navigator, Actions& actions)
        : navigator_(navigator), actions_(actions) {}

    std::string title(const UiState& state) const override {
        return state.strings(Text::Clicker);
    }
    std::vector<Row> rows(const UiState& state) override;

private:
    void addCursors(std::vector<Row>& rows, const UiState& state);
    void addScenarios(std::vector<Row>& rows, const UiState& state);
    void addYourFinger(std::vector<Row>& rows, const UiState& state);
    Row cursorRow(const Cursor& cursor, const UiState& state);

    Navigator& navigator_;
    Actions& actions_;
};

}  // namespace helix::menu
