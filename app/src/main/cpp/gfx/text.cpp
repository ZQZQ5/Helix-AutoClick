#include "gfx/text.h"

#include <cmath>
#include <sstream>

namespace helix {
namespace {
constexpr std::size_t kMaxCached = 192;
}

const TextMask& TextEngine::mask(const std::string& utf8, TextStyle style) {
    // Au demi-pixel près, pour que les petites variations d'échelle partagent le même rendu.
    Key key{utf8, static_cast<int>(std::lround(style.size * 2)), style.font,
            static_cast<int>(std::lround(style.tracking * 1000))};
    if (const auto it = cache_.find(key); it != cache_.end()) return it->second;
    if (cache_.size() >= kMaxCached) cache_.clear();
    return cache_.emplace(std::move(key), rasterizer_->rasterize(utf8, style)).first->second;
}

std::vector<std::string> TextEngine::wrap(const std::string& utf8, TextStyle style,
                                          float maxWidth) {
    std::vector<std::string> lines;
    std::istringstream words(utf8);
    std::string word;
    std::string line;
    const float space = mask("a a", style).advance - 2 * mask("a", style).advance;
    float width = 0;
    while (words >> word) {
        const float w = mask(word, style).advance;
        if (!line.empty() && width + space + w > maxWidth) {
            lines.push_back(std::move(line));
            line.clear();
        }
        width = line.empty() ? w : width + space + w;
        if (!line.empty()) line += ' ';
        line += word;
    }
    if (!line.empty()) lines.push_back(std::move(line));
    return lines;
}

void TextEngine::draw(Canvas& canvas, const std::string& utf8, TextStyle style, Point baseline,
                      Color color, Align align) {
    const TextMask& m = mask(utf8, style);
    float x = baseline.x;
    if (align == Align::Center) x -= m.advance / 2;
    if (align == Align::Right) x -= m.advance;
    canvas.text(m, x, baseline.y, color);
}

void TextEngine::drawAccented(Canvas& canvas, const std::string& utf8, const std::string& accent,
                              TextStyle style, Point baseline, Color color, Color accentColor) {
    const auto at = accent.empty() ? std::string::npos : utf8.find(accent);
    if (at == std::string::npos) {
        draw(canvas, utf8, style, baseline, color);
        return;
    }
    const std::string parts[] = {utf8.substr(0, at), accent, utf8.substr(at + accent.size())};
    for (const std::string& part : parts) {
        if (part.empty()) continue;
        draw(canvas, part, style, baseline, &part == &parts[1] ? accentColor : color);
        baseline.x += mask(part, style).advance;
    }
}

}  // namespace helix
