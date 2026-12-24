#include "ui/painter.h"

#include <cstdio>

#include <algorithm>
#include <cmath>

namespace helix {
namespace {

std::string cut(TextEngine& text, const std::string& value, TextStyle style, float maxWidth) {
    const auto fits = [&](const std::string& s) {
        return text.mask(s, style).advance <= maxWidth;
    };
    if (fits(value)) return value;
    // Part d'une estimation, pour ne pas dessiner chaque longueur possible.
    const float ratio = std::max(0.f, maxWidth) / text.mask(value, style).advance;
    std::string kept =
        value.substr(0, static_cast<std::size_t>(static_cast<float>(value.size()) * ratio));
    while (!kept.empty()) {
        // Ne jamais laisser un caractère UTF-8 à moitié.
        while (!kept.empty() && (value[kept.size()] & 0xC0) == 0x80) kept.pop_back();
        while (!kept.empty() && kept.back() == ' ') kept.pop_back();
        if (kept.empty() || fits(kept + "…")) break;
        kept.pop_back();
    }
    return kept + "…";
}

}  // namespace

float hairline(float u) { return std::max(1.f, std::round(u)); }

std::string hexCode(std::uint32_t rgb) {
    char text[8];
    std::snprintf(text, sizeof text, "#%06X", static_cast<unsigned>(rgb & 0xFFFFFF));
    return text;
}

float luminance(Color c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; }

Rect switchTrack(float right, float middle, float u) {
    return {right - 44 * u, middle - 13 * u, 44 * u, 26 * u};
}

TextStyle fitted(TextEngine& text, const std::string& value, TextStyle style, float maxWidth,
                 float smallest) {
    for (;;) {
        const float width = text.mask(value, style).advance;
        if (width <= maxWidth || style.size <= smallest) return style;
        style.size = std::max(smallest, style.size * std::min(0.97f, maxWidth / width));
    }
}

void Painter::divider(float x, float y, float w) const {
    canvas.roundRect({x, std::round(y), w, hairline(u)}, 0, theme::kLine);
}

void Painter::framed(Rect r, float radius, Color fill, Color line) const {
    canvas.roundRect(r, radius * u, fill);
    canvas.roundRectOutline(r, radius * u, hairline(u), line);
}

void Painter::toggle(Rect track, float on) const {
    canvas.roundRect(track, track.h / 2, mix(theme::kLineStrong, theme::kBlueHigh, on));
    canvas.circle({track.x + track.h / 2 + (track.w - track.h) * on, track.center().y},
                  track.h / 2 - 4 * u, mix(theme::kTextDim, theme::kWhite, on));
}

void Painter::primary(Rect r, const std::string& value, float size, bool pressed) const {
    canvas.roundRect(r, theme::kRadiusLg * u, pressed ? theme::kBlueLow : theme::kBlue);
    label(value, theme::strong(size * su), {r.x + 8 * u, r.y, r.w - 16 * u, r.h}, theme::kWhite,
          Align::Center);
}

void Painter::label(const std::string& value, TextStyle style, Rect box, Color color,
                    Align align) const {
    style = fitted(text, value, style, box.w, kSmallest * style.size);
    const float x = align == Align::Left     ? box.x
                    : align == Align::Center ? box.center().x
                                             : box.right();
    text.draw(canvas, cut(text, value, style, box.w), style,
              {x, box.center().y + 0.357f * style.size}, color, align);
}

}  // namespace helix
