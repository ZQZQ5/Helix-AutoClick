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
// Une icône, un nom, un état, en noir et blanc. Un appui allume ou éteint l'outil, un appui
// maintenu ouvre ses réglages (HomeView). Les places libres attendent les prochains outils.
class ToolGrid {
public:
    struct Card {
        std::optional<Tool> tool;  // Vide : place libre.
        Rect rect;
    };
    struct Layout {
        std::vector<Card> cards;
        float scale = 1;  // Du contenu des cartes, réduit si elles sont petites.
        bool fits = true;
    };

    // `wide` : trois par ligne, quand la place est en largeur.
    static Layout place(Rect area, float u, bool wide);
    static std::optional<Tool> hit(const Layout& layout, Point p);
    // Ce téléphone sait-il s'en servir ? Selon la version d'Android.
    static bool supports(const UiState& state, Tool tool);

    // Renvoie true tant qu'une animation est en cours. `pressed` : la carte sous le doigt, qui
    // s'éclaire avec `held`, de 0 à 1, jusqu'à ouvrir ses réglages.
    bool draw(const Painter& p, const Layout& layout, std::optional<Tool> pressed, float held,
              const UiState& state, float dt);

private:
    struct Status {
        std::string text;
        Color dot;
    };
    static Status statusOf(Tool tool, const UiState& state);
    static void drawIcon(Canvas& canvas, Tool tool, Point center, float s, Color ink, float on);
    void drawCard(const Painter& p, const Card& card, float glow, const UiState& state) const;

    std::array<Eased, kTools.size()> on_{Eased{0, 16}, Eased{0, 16}, Eased{0, 16}};
    bool first_ = true;
};

}  // namespace helix
