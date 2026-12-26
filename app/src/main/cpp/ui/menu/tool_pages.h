#pragma once

#include <string>
#include <vector>

#include "ui/menu/page.h"

// Les pages des outils qui tiennent en quelques lignes. L'autoclick a la sienne : clicker_page.h.
namespace helix::menu {

class CapturePage final : public Page {
public:
    std::string title(const UiState& state) const override {
        return state.strings(Text::Capture);
    }
    std::vector<Row> rows(const UiState& state) override;
};

class RecorderPage final : public Page {
public:
    std::string title(const UiState& state) const override {
        return state.strings(Text::Recorder);
    }
    std::vector<Row> rows(const UiState& state) override;
};

}  // namespace helix::menu
