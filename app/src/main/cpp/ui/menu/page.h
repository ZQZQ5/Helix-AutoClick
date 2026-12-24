#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ui/menu/row.h"
#include "ui/painter.h"
#include "ui/view.h"

namespace helix::menu {

class Page;

// Ce qu'une page peut demander à l'hôte.
class Navigator {
public:
    virtual void push(std::unique_ptr<Page> page) = 0;
    virtual void pop() = 0;
    // Seul chemin pour modifier un réglage : part toujours de la configuration courante.
    // `final` : false pendant un glissement.
    virtual void edit(const UiState& state, const std::function<void(Config&)>& change,
                      bool final) = 0;

protected:
    ~Navigator() = default;
};

// Corps qu'une page dessine elle-même, quand une liste de lignes ne convient pas (le clavier).
// L'hôte garde la carte, l'en-tête et la gestion du doigt.
class Body {
public:
    struct Zone {
        int id = 0;
        Rect rect;
    };
    static constexpr int kNoZone = -1;

    // Taille voulue en dp, pour la place disponible en dp.
    virtual Size size(Size room) const = 0;
    virtual std::vector<Zone> zones(Rect area, float u) const = 0;
    virtual void draw(const Painter& painter, Rect area, int pressed, const UiState& state) = 0;
    virtual void tap(int zone, const UiState& state) = 0;

protected:
    ~Body() = default;
};

class Page {
public:
    virtual ~Page() = default;

    virtual std::string title(const UiState& state) const = 0;
    // Recalculées à chaque image : une page ne garde aucune copie des réglages.
    virtual std::vector<Row> rows(const UiState&) { return {}; }
    virtual Body* body() { return nullptr; }  // Non nul : remplace les lignes.
    // Faux quand ce que la page règle n'existe plus : l'hôte la ferme, avec celles au-dessus.
    virtual bool alive(const UiState&) const { return true; }
};

}  // namespace helix::menu
