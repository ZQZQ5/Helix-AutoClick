#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "ui/menu/page.h"

namespace helix::menu {

struct Hsv {
    int hue = 0;         // 0 à 359
    int saturation = 0;  // 0 à 100
    int value = 0;       // 0 à 100
};

std::uint32_t toRgb(Hsv hsv);
// Un gris n'a pas de teinte, et un noir pas de saturation : reprend alors celles de `previous`.
Hsv toHsv(std::uint32_t rgb, Hsv previous);


// Les couleurs de kCursorTints, communes à toutes les palettes du menu.
std::vector<std::uint32_t> tintPalette();

// La page qui l'ouvre doit fermer avec le curseur concerné : l'hôte ferme alors aussi celle-ci,
// et `read` comme `mark` peuvent compter sur ce curseur.
struct ColorSpec {
    Text title;
    std::function<std::uint32_t(const Config&)> read;
    std::function<void(Config&, std::uint32_t)> store;
    // Non nulle : la page règle la teinte d'un curseur, montré dans l'aperçu. La couleur 0 est
    // alors le style d'origine.
    std::function<CursorMark(const Config&)> mark;
};

// Choix d'une couleur : aperçu, palette, puis teinte, saturation et luminosité.
class ColorPage final : public Page {
public:
    explicit ColorPage(ColorSpec spec) : spec_(std::move(spec)) {}

    std::string title(const UiState& state) const override { return state.strings(spec_.title); }
    std::vector<Row> rows(const UiState& state) override;

private:
    std::uint32_t mixed() const;  // La couleur que donnent les trois curseurs glissants.
    Row component(std::string label, std::string shown, Range range, int Hsv::*part);

    ColorSpec spec_;
    Hsv hsv_;  // Gardé tel quel : repasser par le RVB ferait trembler les curseurs glissants.
};

}  // namespace helix::menu
