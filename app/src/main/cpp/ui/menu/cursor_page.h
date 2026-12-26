#pragma once

#include <string>
#include <vector>

#include "ui/menu/page.h"

namespace helix::menu {

// Tout ce qui se règle pour un seul curseur.
class CursorPage final : public Page {
public:
    CursorPage(Navigator& navigator, Actions& actions, int id)
        : navigator_(navigator), actions_(actions), id_(id) {}

    std::string title(const UiState& state) const override {
        return state.strings(Text::CursorNumber, std::to_string(state.config.numberOf(id_)));
    }
    std::vector<Row> rows(const UiState& state) override;
    bool alive(const UiState& state) const override { return state.config.find(id_) != nullptr; }

private:
    // Un groupe de lignes par section de la page.
    void addTrigger(std::vector<Row>& rows, const Cursor& cursor, const UiState& state);
    void addTiming(std::vector<Row>& rows, const Cursor& cursor, const UiState& state);
    void addMotion(std::vector<Row>& rows, const Cursor& cursor, const UiState& state);
    void addMethod(std::vector<Row>& rows, const Cursor& cursor, const UiState& state);
    void addWatch(std::vector<Row>& rows, const Cursor& cursor, const UiState& state);
    void addImage(std::vector<Row>& rows, const Cursor& cursor, const UiState& state);
    void addText(std::vector<Row>& rows, const Cursor& cursor, const UiState& state);
    void addColor(std::vector<Row>& rows, const Cursor& cursor, const UiState& state);
    void addAppearance(std::vector<Row>& rows, const Cursor& cursor, const UiState& state);

    Navigator& navigator_;
    Actions& actions_;
    int id_;
};

}  // namespace helix::menu
