#pragma once

#include <string>
#include <vector>

#include "ui/menu/page.h"

namespace helix::menu {

// Les nouveautés de la version installée.
class NotesPage final : public Page {
public:
    explicit NotesPage(const Version& version);

    std::string title(const UiState& state) const override;
    std::vector<Row> rows(const UiState& state) override;

private:
    const Version version_;
    const std::vector<NoteLine> notes_;
};

}  // namespace helix::menu
