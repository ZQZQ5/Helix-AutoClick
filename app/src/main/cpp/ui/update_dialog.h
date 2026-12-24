#pragma once

#include <string>
#include <vector>

#include "ui/painter.h"
#include "ui/scroller.h"
#include "ui/view.h"

namespace helix {

// Une mise à jour lancée : étape, pourcentage et barre. Commun à la fenêtre et à l'accueil.
class UpdateProgress {
public:
    // Vrai une fois lancée : l'avancement remplace alors le bouton.
    static bool visible(const UpdateFlow& update);

    // Vrai tant que la barre bouge d'elle-même, faute de connaître la taille à télécharger.
    bool step(const UpdateFlow& update, float dt, bool animate);
    void draw(const Painter& p, Rect area, const UpdateFlow& update, const Strings& strings) const;

private:
    float phase_ = 0;  // Place du morceau de barre qui va et vient, de 0 à 1.
};

// L'annonce d'une nouvelle version, par-dessus l'écran principal : journal des modifications,
// croix et bouton. Elle reste ouverte pour montrer l'avancement.
class UpdateDialog {
public:
    // Un texte coupé à la largeur, et la place de sa première ligne.
    struct Words {
        std::vector<std::string> lines;
        TextStyle style;
        Rect line;

        float height() const { return line.h * static_cast<float>(lines.size()); }
    };

    // Tout est calculé ici : le dessin, le toucher et les tests partagent les mêmes zones.
    struct Layout {
        float u = 1;
        float su = 1;
        Rect card;
        Words title;
        Rect version;
        Rect close;
        Rect notes;    // Partie qui défile ; vide sans journal.
        Words notice;  // Ce que l'installation interrompt.
        Rect action;   // Bouton, ou avancement.
    };

    UpdateDialog(TextEngine& text, Actions& actions) : text_(text), actions_(actions) {}

    // Ouvre la fenêtre s'il y a une version à annoncer, ou la ferme si elle n'a plus d'objet.
    // À appeler avant draw() et touch(). Vrai si elle est ouverte : tous les touchers sont à elle.
    bool follow(const UiState& state);
    bool open() const { return open_; }

    // `insets` : bords de l'écran pris par le système. Renvoie true tant qu'une animation est en
    // cours.
    bool draw(Canvas& canvas, const Metrics& metrics, Insets insets, const UiState& state,
              float dt);
    void touch(const TouchEvent& event, const Metrics& metrics, Insets insets,
               const UiState& state);

    Layout layout(const Metrics& metrics, Insets insets, const UiState& state);

private:
    enum class Target { None, Veil, Card, Close, Action };

    // Une ligne du journal, coupée à la largeur de la carte.
    struct Line {
        std::string text;
        NoteLine::Kind kind = NoteLine::Kind::Text;
        bool first = false;  // Celle qui porte la puce.
        float y = 0;
    };

    void wrapNotes(const std::string& notes, float width, float u, float su);
    static Target hit(const Layout& l, Point p);
    void drawNotes(Canvas& canvas, const Layout& l);
    void close();

    TextEngine& text_;
    Actions& actions_;

    bool open_ = false;
    Eased shown_{0, 16};
    UpdateProgress progress_;

    // Le journal mis en page : couper des centaines de mots à chaque image serait trop lent.
    std::string wrapped_;
    float wrappedWidth_ = 0;
    float wrappedScale_ = 0;
    std::vector<Line> lines_;
    float linesHeight_ = 0;
    Layer view_;
    Scroller scroll_;

    Target pressed_ = Target::None;
    bool scrolling_ = false;
    Point grab_{};
};

}  // namespace helix
