#pragma once

#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "gfx/canvas.h"

namespace helix {

// Mêmes valeurs que NativeBridge.FONTS.
enum class Font { Regular = 0, SemiBold = 1, Mono = 2, MonoSemiBold = 3 };
enum class Align { Left, Center, Right };

struct TextStyle {
    float size = 16;  // En pixels.
    Font font = Font::Regular;
    float tracking = 0;  // Interlettrage, en fraction de la taille.
};

// Fourni par la plateforme : Paint sur Android, GDI pour l'aperçu sur PC.
class TextRasterizer {
public:
    virtual ~TextRasterizer() = default;
    virtual TextMask rasterize(const std::string& utf8, TextStyle style) = 0;
};

// Mise en cache et mise en page du texte. À n'utiliser que depuis le thread d'interface.
class TextEngine {
public:
    explicit TextEngine(std::unique_ptr<TextRasterizer> rasterizer)
        : rasterizer_(std::move(rasterizer)) {}

    const TextMask& mask(const std::string& utf8, TextStyle style);
    std::vector<std::string> wrap(const std::string& utf8, TextStyle style, float maxWidth);

    void draw(Canvas& canvas, const std::string& utf8, TextStyle style, Point baseline, Color color,
              Align align = Align::Left);
    // Comme draw(), avec le mot `accent` dans une autre couleur s'il est sur cette ligne.
    void drawAccented(Canvas& canvas, const std::string& utf8, const std::string& accent,
                      TextStyle style, Point baseline, Color color, Color accentColor);

private:
    using Key = std::tuple<std::string, int, Font, int>;

    std::unique_ptr<TextRasterizer> rasterizer_;
    std::map<Key, TextMask> cache_;
};

}  // namespace helix
