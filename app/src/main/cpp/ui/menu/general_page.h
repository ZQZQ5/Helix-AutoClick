#pragma once

#include <string>
#include <vector>

#include "ui/menu/page.h"

namespace helix::menu {

// La première page : les outils, puis ce qui leur est commun.
class GeneralPage final : public Page {
public:
    GeneralPage(Navigator& navigator, Actions& actions)
        : navigator_(navigator), actions_(actions) {}

    std::string title(const UiState& state) const override {
        return state.strings(Text::Settings);
    }
    std::vector<Row> rows(const UiState& state) override;

private:
    // Un groupe de lignes par section de la page.
    // La version installée et ses nouveautés ; à la place, celle à installer s'il y en a une.
    void addVersion(std::vector<Row>& rows, const UiState& state);
    void addSearch(std::vector<Row>& rows, const UiState& state);  // Une mise à jour, à la demande.
    void addTools(std::vector<Row>& rows, const UiState& state);
    void addDisplay(std::vector<Row>& rows, const UiState& state);
    void addUpdates(std::vector<Row>& rows, const UiState& state);

    Navigator& navigator_;
    Actions& actions_;
};

}  // namespace helix::menu
