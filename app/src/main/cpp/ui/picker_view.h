#pragma once

#include <functional>

#include "gfx/canvas.h"
#include "ui/view.h"

namespace helix {

// La pipette : l'écran figé, une loupe qui suit le doigt, et la couleur visée. Part de la
// couleur sous le curseur, donc valider tout de suite suffit dans le cas le plus courant.
class PickerView {
public:
    // Couleur en un point de l'image figée, telle que la verront les conditions de couleur.
    using ReadColor = std::function<std::uint32_t(const Layer& image, Point at)>;

    PickerView(TextEngine& text, Actions& actions, ReadColor readColor)
        : text_(text), actions_(actions), readColor_(std::move(readColor)) {}

    // Prend l'image pour elle ; `start` en pixels d'écran. `place` : c'est l'endroit qui compte, et non sa
    // couleur.
    void open(Layer image, Point start, bool place);
    void close();  // Rend la mémoire de l'image.

    void draw(Canvas& canvas, const Metrics& metrics, const UiState& state);
    void touch(const TouchEvent& event, const Metrics& metrics);

private:
    enum class Button { None, Cancel, Confirm };

    struct Layout {
        float u = 1;
        Rect bar;
        Rect swatch;
        Rect cancel;
        Rect confirm;
        Point loupe;
        float loupeRadius = 0;
    };

    Layout layout(const Metrics& metrics) const;
    static Button hit(const Layout& l, Point p);
    void aim(Point at);
    void drawLoupe(Canvas& canvas, const Layout& l) const;
    void drawBar(Canvas& canvas, const Layout& l, const UiState& state);

    TextEngine& text_;
    Actions& actions_;
    const ReadColor readColor_;

    Layer image_;
    Point aim_{};
    std::uint32_t rgb_ = 0;
    bool place_ = false;
    Button pressed_ = Button::None;
    bool aiming_ = false;
    Point grabOffset_{};
};

}  // namespace helix
