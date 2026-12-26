#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "ui/animation.h"
#include "ui/painter.h"
#include "ui/view.h"

namespace helix {

// Les outils sur l'écran principal : des cartes verticales, deux par ligne, six places en tout.
// Toucher une carte l'allume ou l'éteint ; sa roue crantée ouvre ses réglages. Les places encore
// libres attendent les prochains outils.
class ToolGrid {
public:
    struct Card {
        std::optional<Tool> tool;  // Vide : place libre.
        Rect rect;
        Rect settings;  // Zone tactile de la roue crantée.
    };
    struct Layout {
        std::vector<Card> cards;
        float scale = 1;  // Du contenu des cartes, réduit si elles sont petites.
        bool fits = true;
    };
    struct Target {
        std::optional<Tool> tool;
        bool settings = false;
        friend bool operator==(const Target&, const Target&) = default;
    };

    // `wide` : trois par ligne, quand la place est en largeur.
    static Layout place(Rect area, float u, bool wide);
    static Target hit(const Layout& layout, Point p);
    // Ce téléphone sait-il s'en servir ? Selon la version d'Android.
    static bool supports(const UiState& state, Tool tool);

    // Renvoie true tant qu'une animation est en cours. `pressed` : ce qui est sous le doigt.
    bool draw(const Painter& p, const Layout& layout, const Target& pressed, const UiState& state,
              float dt);

private:
    struct Detail {
        std::string text;
        Color color = theme::kTextDim;
    };
    static std::array<Detail, 2> details(Tool tool, const UiState& state);
    static void drawEmpty(const Painter& p, Rect card);
    void drawCard(const Painter& p, const Card& card, const Target& pressed,
                  const UiState& state) const;

    std::array<Eased, kTools.size()> on_{Eased{0, 16}, Eased{0, 16}, Eased{0, 16}};
    bool first_ = true;
};

}  // namespace helix
