#pragma once

#include <optional>
#include <vector>

#include "core/screen_text.h"
#include "gfx/canvas.h"
#include "ui/pick_bar.h"
#include "ui/view.h"

namespace helix {

// Choisir un texte : l'écran figé, où ce qui a pu être lu est mis en valeur. Un appui choisit la ligne ;
// un second n'en garde que le mot touché.
class TextPickView {
public:
    TextPickView(TextEngine& text, Actions& actions) : text_(text), actions_(actions) {}

    void open(Layer image);  // Prend l'image pour elle. La lecture prend encore un instant.
    void show(const Words& words, const Metrics& metrics);
    void close();            // Rend la mémoire de l'image.

    void draw(Canvas& canvas, const Metrics& metrics, const UiState& state);
    void touch(const TouchEvent& event, const Metrics& metrics);

private:
    const Piece* chosen() const;
    std::optional<Rect> chosenBox() const;
    void choose(Point p, float u);

    TextEngine& text_;
    Actions& actions_;

    Layer image_;
    Layer dimmed_;
    std::vector<TextLine> lines_;
    bool reading_ = true;
    int line_ = -1;  // Indice de la ligne choisie, puis du morceau ; -1 : aucun, ou la ligne entière.
    int part_ = -1;
    bool barOnTop_ = false;

    PickBar::Button pressed_ = PickBar::Button::None;
    std::optional<Point> down_;  // Un doigt posé sur l'image, qui n'a pas glissé.
};

}  // namespace helix
