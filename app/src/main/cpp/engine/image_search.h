#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/picture.h"
#include "engine/screen_image.h"

namespace helix {

// Une image en rouge, vert et bleu séparés, plus sa clarté : le calcul va bien plus vite ainsi.
struct Planes {
    int width = 0;
    int height = 0;
    std::array<std::vector<std::uint8_t>, 4> data;  // R, V, B, clarté.

    const std::uint8_t* row(int plane, int y) const {
        return data[static_cast<std::size_t>(plane)].data() +
               static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
    }
};

// La même image, puis réduite de moitié à chaque niveau.
class Pyramid {
public:
    static constexpr int kLevels = 4;

    Pyramid() = default;
    // `levels` : inutile de réduire au-delà de ce qui servira.
    Pyramid(const void* pixels, int width, int height, std::size_t stride, int levels = kLevels);

    int levels() const { return static_cast<int>(levels_.size()); }
    const Planes& at(int level) const { return levels_[static_cast<std::size_t>(level)]; }

private:
    std::vector<Planes> levels_;
};

// Un rectangle de l'image cherchée, et de quoi le comparer vite.
struct PatternPart {
    int left = 0;
    int top = 0;
    int width = 0;
    int height = 0;
    std::array<double, 4> total{};  // Par plan.
    std::array<double, 4> square{};
};

// Une image à chercher, préparée une fois pour toutes.
//
// Un doigt entoure rarement un bouton au pixel près : le bord du cadre montre souvent un peu de décor, qui
// change quand le bouton se déplace. On compare donc l'image entière, et aussi son cœur, sans ce bord. Un
// cœur uni ne compte pas : il ressemblerait à n'importe quel aplat.
class Pattern {
public:
    explicit Pattern(const Picture& picture);

    int width() const { return pyramid_.at(0).width; }
    int height() const { return pyramid_.at(0).height; }

private:
    friend std::optional<struct Match> findPicture(const Pyramid&, const Pattern&);
    Pyramid pyramid_;
    std::vector<std::vector<PatternPart>> parts_;  // Par niveau : l'image entière, puis ses cœurs.
    int coarsest_ = 0;  // Où commencer : le plus petit niveau encore reconnaissable.
};

struct Match {
    int x = 0;  // Coin haut gauche, en pixels d'écran.
    int y = 0;
    float score = 0;  // Ressemblance, de 0 à 1.
};

// L'endroit de l'écran qui ressemble le plus à l'image, à la même taille. À ressemblance presque égale,
// le plus haut. Vide si l'écran est plus petit qu'elle.
std::optional<Match> findPicture(const Pyramid& screen, const Pattern& pattern);

}  // namespace helix
