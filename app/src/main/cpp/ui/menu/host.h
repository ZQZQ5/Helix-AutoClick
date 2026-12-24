#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "ui/animation.h"
#include "ui/menu/page.h"
#include "ui/menu/row_view.h"

namespace helix::menu {

// Affiche une pile de pages dans une carte centrée : en-tête, défilement et toucher. Ne connaît
// aucune page en particulier ; row_view.h place et dessine les lignes.
class Host final : public Navigator {
public:
    // Tout est calculé ici : le dessin, le toucher et les tests partagent les mêmes zones.
    struct Layout {
        float u = 1;
        float su = 1;
        Rect card;
        Rect header;
        Rect back;  // Vide sur la première page.
        Rect close;
        Rect body;      // Tout ce qui est sous l'en-tête.
        Rect viewport;  // La partie du corps qui défile.
        float maxScroll = 0;
        std::vector<PlacedRow> rows;  // Défilement compris.
        std::vector<Body::Zone> bodyZones;

        const PlacedRow* find(const std::string& label) const;
    };

    Host(TextEngine& text, Actions& actions) : text_(text), actions_(actions) {}

    void open(std::unique_ptr<Page> first);  // Oublie les pages précédentes.
    void push(std::unique_ptr<Page> page) override;
    void pop() override;
    void edit(const UiState& state, const std::function<void(Config&)>& change,
              bool final) override;

    // Renvoie true tant qu'une animation est en cours.
    bool draw(Canvas& canvas, const Metrics& metrics, const UiState& state, float dt);
    void touch(const TouchEvent& event, const Metrics& metrics, const UiState& state);

    Layout layout(const Metrics& metrics, const UiState& state);
    std::string title(const UiState& state);

private:
    static constexpr float kGlide = 6;  // Freinage du défilement après le lever du doigt.

    // Une page ouverte, et ce qu'il faut pour la retrouver telle quelle en y revenant.
    struct Entry {
        std::unique_ptr<Page> page;
        Eased scroll{0, kGlide};
        std::map<std::string, Eased> switches;
        Size screen{};
        float top = 0;  // Haut de la carte à l'ouverture, pour qu'elle grandisse vers le bas.
    };

    struct Target {
        enum class Area { None, Outside, Card, Back, Close, Row, Body };
        Area area = Area::None;
        int row = 0;
        int zone = 0;
        friend bool operator==(const Target&, const Target&) = default;
    };

    enum class Gesture { None, Press, Scroll, Slide };

    Entry& top() { return stack_.back(); }
    void dropDeadPages(const UiState& state);
    void forgetTouch();
    void close();

    void placeCard(Layout& l, Size screen, float content, float marginY);

    static Target hit(const Layout& l, Point p);
    void beginDrag(const Layout& l, Point p);
    void slide(const Layout& l, const Target& target, float x, const UiState& state, bool final);
    void tap(const Layout& l, const Target& target, const UiState& state);
    void tapRow(const Layout& l, const Target& target, const UiState& state);

    void drawHeader(const Painter& p, const Layout& l, const UiState& state);
    bool drawRows(Canvas& canvas, Layout& l, const UiState& state, float dt);
    const Eased& stepSwitch(const Row& row, const UiState& state, float dt);
    bool coast(float dt, const UiState& state);

    TextEngine& text_;
    Actions& actions_;

    std::vector<Entry> stack_;
    std::unique_ptr<Page> closing_;  // La page qui vient de se fermer peut encore s'exécuter.
    Layer rows_;  // Les lignes sont dessinées à part, puis recopiées : rien ne dépasse.

    Target pressed_;
    Gesture gesture_ = Gesture::None;
    Point grab_{};
    float grabScroll_ = 0;
    float lastScroll_ = 0;
    float velocity_ = 0;  // En pixels par seconde, pour l'élan au lever du doigt.
    std::string armed_;   // Bouton à confirmer, déjà touché une fois.
};

}  // namespace helix::menu
