#pragma once

#include <memory>

#include "ui/view.h"

namespace helix {

namespace menu {
class Host;
}

// Le menu de réglages, par-dessus l'appli en cours. Façade : le reste de l'appli ne connaît
// que cette classe, les pages vivent dans ui/menu/.
class MenuView {
public:
    MenuView(TextEngine& text, Actions& actions);
    ~MenuView();

    void open();              // Sur la page générale.
    void openClicker();       // Sur celle de l'autoclick ; « retour » mène à la page générale.
    void openCursor(int id);  // Sur la page d'un curseur ; « retour » mène à l'autoclick.

    // Renvoie true tant qu'une animation est en cours.
    bool draw(Canvas& canvas, const Metrics& metrics, const UiState& state, float dt);
    void touch(const TouchEvent& event, const Metrics& metrics, const UiState& state);

private:
    Actions& actions_;
    std::unique_ptr<menu::Host> host_;
};

}  // namespace helix
