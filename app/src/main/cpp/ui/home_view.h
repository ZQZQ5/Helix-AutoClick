#pragma once

#include <optional>
#include <string>
#include <vector>

#include "ui/animation.h"
#include "ui/tool_grid.h"
#include "ui/update_dialog.h"
#include "ui/view.h"

namespace helix {

// L'écran principal, dans l'esprit de helix.kim. Tant que l'accès manque : le grand logo, un titre et
// le bouton d'autorisation. Ensuite : les outils en cartes, et de quoi afficher le panneau.
// La langue se choisit en haut. Une nouvelle version s'annonce par-dessus ; une fois l'annonce
// fermée, une ligne la propose.
class HomeView {
public:
    HomeView(TextEngine& text, Actions& actions)
        : text_(text), actions_(actions), announce_(text, actions) {}

    void setInsets(Insets insets) { insets_ = insets; }

    bool draw(Canvas& canvas, const Metrics& metrics, const UiState& state, float dt);
    void touch(const TouchEvent& event, const Metrics& metrics, const UiState& state);

private:
    enum class Button { None, Update, Card, Toggle, Settings, Authorize, Help, French, English };
    struct Target {
        Button button = Button::None;
        std::optional<Tool> tool{};  // La carte, pour Button::Card.
        friend bool operator==(const Target&, const Target&) = default;
    };

    // Tout est calculé ici, une fois par image : dessin et toucher partagent les mêmes zones.
    struct Layout {
        float u = 1;   // Pixels par dp, réduit si la fenêtre est trop petite.
        float su = 1;  // Idem pour le texte, avec la taille de police choisie par l'utilisateur.
        bool fits = true;
        Rect logo;
        Point title;
        float titleSize = 0;  // 0 : pas la place de l'écrire à côté du choix de langue.
        Rect languages;
        Rect languagesTouch;  // Plus grande que le dessin, pour le doigt.
        std::vector<std::string> headline;
        float headlineSize = 0;
        float headlineTop = 0;
        std::vector<std::string> lead;
        float leadTop = 0;
        Rect updateRow;  // Vide sans mise à jour à proposer.
        // Accès donné.
        ToolGrid::Layout tools;
        Rect bar;  // « Afficher le panneau ».
        Rect switchTrack;
        Rect gear;  // Tous les réglages.
        // Accès à demander.
        Rect hero;
        Rect authorize;
        Rect help;  // « Accès refusé ? », ou « Retour » une fois l'explication ouverte.
    };

    Layout layout(const Metrics& metrics, const UiState& state);
    Layout layoutLocked(const Metrics& metrics, const UiState& state, float shrink, bool withLead);
    // `words`, en largeur seulement : 0 = ni titre ni explication, 1 = le titre, 2 = les deux.
    Layout layoutTools(const Metrics& metrics, const UiState& state, float shrink, int words);
    static bool isWide(Size size, float u);
    Layout withScale(const Metrics& metrics, float shrink) const;
    // Le logo, le nom et le choix de langue, de `left` à `right`. Rend le bas de l'en-tête.
    float placeHeader(Layout& l, const Metrics& metrics, float left, float right);
    // Rendent la hauteur prise, à partir de l'emplacement donné.
    float placeHeadline(Layout& l, const UiState& state, float size, float top, float width);
    float placeLead(Layout& l, const UiState& state, float width);
    float updateHeight(const Layout& l, const UiState& state) const;

    Target hit(Point p, const Layout& l) const;
    void act(const Target& target, const UiState& state);
    void drawWords(Canvas& canvas, const Layout& l, const UiState& state);
    void drawLanguages(Canvas& canvas, const Layout& l);
    void drawHero(Canvas& canvas, const Layout& l);
    void drawAuthorize(Canvas& canvas, const Layout& l, const Strings& strings);
    void drawHelp(Canvas& canvas, const Layout& l, const Strings& strings);
    void drawBar(const Painter& p, const Layout& l, const UiState& state);
    void drawUpdate(const Painter& p, const Layout& l, const UiState& state);
    // Réduit un titre trop large, juste ce qu'il faut et sans plancher : il ne se coupe jamais.
    // Les libellés du menu, eux, restent lisibles quitte à être coupés (Painter::label).
    TextStyle scaledTo(float maxWidth, const std::string& utf8, TextStyle style);

    TextEngine& text_;
    Actions& actions_;
    Insets insets_{};

    ToolGrid grid_;
    Eased switch_{0, 16};    // Position de l'interrupteur du panneau.
    Eased language_{0, 16};  // Place du fond bleu : 0 = FR, 1 = EN.
    bool first_ = true;
    bool helping_ = false;  // Explique comment débloquer l'accès, à la place de le demander.

    // Halo, grille et grand logo : redessinés seulement quand leur place change.
    Layer heroLayer_;
    Rect heroArea_{};

    UpdateDialog announce_;
    UpdateProgress progress_;

    Target pressed_;
    float heldFor_ = 0;  // Depuis combien de secondes une carte est tenue.
};

}  // namespace helix
