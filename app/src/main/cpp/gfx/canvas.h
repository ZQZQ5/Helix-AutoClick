#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/geometry.h"
#include "core/picture.h"

namespace helix {

struct Color {
    float r = 0;
    float g = 0;
    float b = 0;
    float a = 1;

    static constexpr Color hex(std::uint32_t rgb, float alpha = 1.f) {
        return {static_cast<float>((rgb >> 16) & 0xFF) / 255.f,
                static_cast<float>((rgb >> 8) & 0xFF) / 255.f,
                static_cast<float>(rgb & 0xFF) / 255.f, alpha};
    }
    Color fade(float k) const { return {r, g, b, a * k}; }
};

inline Color mix(Color a, Color b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t,
            a.a + (b.a - a.a) * t};
}

// Texte déjà rasterisé : un octet de couverture par pixel.
struct TextMask {
    int width = 0;
    int height = 0;
    int baseline = 0;   // Distance du haut du masque à la ligne de base.
    float advance = 0;  // Largeur typographique, pour l'alignement.
    std::vector<std::uint8_t> coverage;
};

class Layer;

// Dessin anticrénelé dans une image RGBA 8888 prémultipliée (le format des Bitmap Android).
class Canvas {
public:
    Canvas(void* pixels, int width, int height, std::size_t strideBytes)
        : pixels_(static_cast<std::uint8_t*>(pixels)), width_(width), height_(height),
          stride_(strideBytes) {}

    int width() const { return width_; }
    int height() const { return height_; }

    void clear(Color c);
    // Recopie une image opaque, sans mélange.
    void copy(const Layer& layer, int x, int y);
    // Seulement cette partie, à la même place.
    void copyPart(const Layer& layer, Rect part);
    // Une image opaque, étirée ou réduite pour remplir `r`, aux coins arrondis.
    void picture(const std::uint32_t* pixels, int width, int height, Rect r, float radius);
    // Loupe ronde : agrandit `layer` autour du pixel `focus`, une case de `cell` pixels par pixel.
    void magnify(const Layer& layer, Point focus, Point center, float radius, float cell);
    void roundRect(Rect r, float radius, Color c);
    void roundRectOutline(Rect r, float radius, float width, Color c);
    // À recouvrir ensuite par la forme elle-même : le centre, caché, n'est pas dessiné.
    void shadow(Rect r, float radius, float blur, Color c);
    // Halo qui s'éteint du centre vers `radius`, tramé pour éviter les paliers sur fond noir.
    void glow(Point center, float radius, Color c);
    // Points espacés de `pitch`, estompés du centre vers les bords de l'ellipse `area`.
    void dotGrid(Rect area, float pitch, float radius, Color c);
    void circle(Point center, float radius, Color c);
    void ring(Point center, float radius, float width, Color c);
    // Angles en radians, sens horaire à l'écran, extrémités arrondies.
    void arc(Point center, float radius, float width, float start, float sweep, Color c);
    void line(Point from, Point to, float width, Color c);
    void triangle(Point a, Point b, Point c, float rounding, Color color);
    void text(const TextMask& mask, float x, float baseline, Color c);

private:
    struct Paint {
        std::uint32_t r, g, b, a;  // Prémultipliés, 0 à 255.
    };

    static Paint premultiply(Color c);
    std::uint32_t* row(int y) {
        return reinterpret_cast<std::uint32_t*>(pixels_ + static_cast<std::size_t>(y) * stride_);
    }
    static void blend(std::uint32_t& dst, const Paint& p, std::uint32_t coverage);

    // Remplit `bounds` avec coverage(x, y), évaluée au centre de chaque pixel.
    template <class Coverage>
    void fill(Rect bounds, Color c, Coverage&& coverage);

    std::uint8_t* pixels_;
    int width_;
    int height_;
    std::size_t stride_;
};

// Image hors écran, pour garder un fond coûteux d'une image à l'autre.
class Layer {
public:
    void resize(int width, int height) {
        width_ = width;
        height_ = height;
        pixels_.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0);
    }
    // Copie une image RGBA 8888 ; `stride` en octets.
    void assign(const void* pixels, int width, int height, std::size_t stride);
    // Une copie de cette partie, en pixels entiers à l'intérieur de l'image.
    Picture cut(Rect part) const;
    void dim(float light);  // Assombrit : 0 = noir, 1 = inchangé.
    int width() const { return width_; }
    int height() const { return height_; }
    const std::uint32_t* row(int y) const {
        return pixels_.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width_);
    }
    Canvas canvas() {
        return {pixels_.data(), width_, height_, static_cast<std::size_t>(width_) * 4};
    }

private:
    int width_ = 0;
    int height_ = 0;
    std::vector<std::uint32_t> pixels_;
};

}  // namespace helix
