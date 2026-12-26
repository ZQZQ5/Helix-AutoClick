#pragma once

#include <string>

#include "ui/animation.h"
#include "ui/view.h"

namespace helix {

// La notif en haut de l'écran : « Capture réussie ». Descend, reste un instant, puis remonte. Elle ne
// se touche pas : les doigts et les clics la traversent.
class BannerView {
public:
    struct Message {
        bool good = true;
        std::string title;
        std::string detail;
    };

    explicit BannerView(TextEngine& text) : text_(text) {}

    // Sur l'écran, sous l'encoche ou la barre d'état.
    static Rect bounds(Size screen, Insets cutout, float density);

    void show(Message message);  // Remplace celle qui est affichée.
    void hide() { left_ = 0, shown_.snap(0); }
    bool visible() const { return left_ > 0 || shown_.value() > 0; }

    // Renvoie true tant qu'il faut redessiner.
    bool draw(Canvas& canvas, const Metrics& metrics, bool animate, float dt);

private:
    TextEngine& text_;
    Message message_;
    float left_ = 0;       // Secondes à rester affichée.
    Eased shown_{0, 13};  // 0 = remontée, 1 = en place.
};

}  // namespace helix
