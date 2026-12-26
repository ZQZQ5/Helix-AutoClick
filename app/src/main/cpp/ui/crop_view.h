#pragma once

#include <optional>

#include "gfx/canvas.h"
#include "ui/view.h"

namespace helix {

// Choisir une image : l'écran figé, un cadre à tracer autour du bouton, et le point où cliquer
// dessus. Un simple appui pose déjà un cadre autour du doigt.
class CropView {
public:
    CropView(TextEngine& text, Actions& actions) : text_(text), actions_(actions) {}

    void open(Layer image);  // Prend l'image pour elle.
    void close();            // Rend la mémoire de l'image.
    const Layer& image() const { return image_; }

    void draw(Canvas& canvas, const Metrics& metrics, const UiState& state);
    void touch(const TouchEvent& event, const Metrics& metrics);

private:
    enum class Button { None, Cancel, Confirm };
    // Ce que déplace le doigt.
    enum class Hold { None, Drawing, Corner, Frame, Click };

    struct Layout {
        float u = 1;
        Rect bar;
        Rect cancel;
        Rect confirm;
    };

    Layout layout(const Metrics& metrics) const;
    Button hit(const Layout& l, Point p) const;
    Point clickPoint() const;
    void grab(Point p, float u);
    void drag(Point p, float u);
    void release(float u);
    Rect bounded(Rect r) const;  // Ramené dans l'image, en pixels entiers.
    void drawBar(Canvas& canvas, const Layout& l, const UiState& state);

    TextEngine& text_;
    Actions& actions_;

    Layer image_;
    Layer dimmed_;  // La même, assombrie : tout ce qui est hors du cadre.
    std::optional<Rect> frame_;
    Point click_{0.5f, 0.5f};  // En fraction du cadre.

    Button pressed_ = Button::None;
    Hold hold_ = Hold::None;
    Point anchor_{};      // Le coin opposé à celui que tient le doigt.
    Point grabOffset_{};  // Du doigt à ce qu'il tient.
};

}  // namespace helix
