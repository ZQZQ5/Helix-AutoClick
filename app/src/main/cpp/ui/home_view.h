#pragma once

#include <string>
#include <vector>

#include "ui/animation.h"
#include "ui/update_dialog.h"
#include "ui/view.h"

namespace helix {

// L'écran principal, composé comme la page d'accueil de helix.kim : le grand logo, un titre,
// puis la carte « Réglages rapides » ou le bouton d'autorisation. La langue se choisit en haut.
// Une nouvelle version s'annonce par-dessus ; une fois l'annonce fermée, une ligne la propose.
class HomeView {
public:
    HomeView(TextEngine& text, Actions& actions)
        : text_(text), actions_(actions), announce_(text, actions) {}

    void setInsets(Insets insets) { insets_ = insets; }

    bool draw(Canvas& canvas, const Metrics& metrics, const UiState& state, float dt);
    void touch(const TouchEvent& event, const Metrics& metrics, const UiState& state);

private:
    enum class Button { None, Update, Toggle, Interval, Authorize, Help, French, English };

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
        Rect hero;
        std::vector<std::string> headline;
        float headlineSize = 0;
        std::vector<std::string> lead;
        float headlineTop = 0;
        float leadTop = 0;
        Rect card;
        Rect updateRow;  // Vide sans mise à jour à proposer.
        Rect cardHeader;
        Rect toggleRow;
        Rect switchTrack;
        Rect intervalRow;
        Rect gear;
        Rect authorize;
        Rect help;  // « Accès refusé ? », ou « Retour » une fois l'explication ouverte.
    };

    struct Cell {
        std::string text;
        TextStyle style;
        Color color;
    };

    Layout layout(const Metrics& metrics, const UiState& state);
    Layout layoutAt(const Metrics& metrics, const UiState& state, float shrink, bool withLead);
    Button hit(Point p, const Layout& l) const;
    void drawLanguages(Canvas& canvas, const Layout& l);
    void drawHero(Canvas& canvas, const Layout& l);
    void drawAuthorize(Canvas& canvas, const Layout& l, const Strings& strings);
    void drawHelp(Canvas& canvas, const Layout& l, const Strings& strings);
    void drawCard(Canvas& canvas, const Layout& l, const UiState& state);
    void drawUpdate(const Painter& p, const Layout& l, const UiState& state);
    // Réduit un titre trop large, juste ce qu'il faut et sans plancher : il ne se coupe jamais.
    // Les libellés du menu, eux, restent lisibles quitte à être coupés (Painter::label).
    TextStyle scaledTo(float maxWidth, const std::string& utf8, TextStyle style);
    // Un libellé à gauche et sa valeur à droite, réduits ensemble s'ils se touchent.
    void drawPair(Canvas& canvas, float left, float right, float axis, float gap,
                  const Cell& label, const Cell& value);

    TextEngine& text_;
    Actions& actions_;
    Insets insets_{};

    Eased lit_{0, 7};        // Le point du grand logo s'allume avec le panneau.
    Eased switch_{0, 16};    // Position de l'interrupteur.
    Eased active_{0, 8};     // En train de cliquer.
    Eased language_{0, 16};  // Place du fond bleu : 0 = FR, 1 = EN.
    bool first_ = true;
    bool helping_ = false;  // Explique comment débloquer l'accès, à la place de le demander.

    // Halo, grille et grand logo : redessinés seulement quand leur place change.
    Layer heroLayer_;
    Rect heroArea_{};

    UpdateDialog announce_;
    UpdateProgress progress_;

    Button pressed_ = Button::None;
};

}  // namespace helix
