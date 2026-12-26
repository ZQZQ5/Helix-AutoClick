#include "ui/icons.h"

namespace helix::icons {
namespace {
constexpr float kStroke = 1.7f;
}

void gear(Canvas& canvas, Point center, float s, Color c) {
    constexpr int kTeeth = 8;
    canvas.ring(center, 5.9f * s, 1.9f * s, c);
    canvas.ring(center, 2.3f * s, 1.5f * s, c);
    for (int i = 0; i < kTeeth; ++i) {
        const float angle = 6.2831853f * (static_cast<float>(i) + 0.5f) / kTeeth;
        const Point out{std::cos(angle), std::sin(angle)};
        canvas.line(center + out * (7.0f * s), center + out * (8.1f * s), 2.5f * s, c);
    }
}

void cross(Canvas& canvas, Point center, float s, Color c) {
    const float d = 4.4f * s;
    canvas.line(center - Point{d, d}, center + Point{d, d}, kStroke * s, c);
    canvas.line(center + Point{-d, d}, center + Point{d, -d}, kStroke * s, c);
}

void check(Canvas& canvas, Point center, float s, Color c) {
    const Point corner = center + Point{-1.6f, 4.2f} * s;
    canvas.line(center + Point{-5.6f, 0.2f} * s, corner, 2.f * s, c);
    canvas.line(corner, center + Point{5.8f, -4.4f} * s, 2.f * s, c);
}

void camera(Canvas& canvas, Point center, float s, Color c) {
    const Rect body = Rect::around(center + Point{0, 1.1f * s}, 18.4f * s, 13.2f * s);
    canvas.roundRectOutline(body, 3.6f * s, kStroke * s, c);
    canvas.ring(center + Point{0, 1.1f * s}, 3.4f * s, kStroke * s, c);
    // Le viseur, posé sur le bord du boîtier.
    canvas.line({center.x - 3 * s, body.y - 1.7f * s}, {center.x + 3 * s, body.y - 1.7f * s},
                kStroke * s, c);
}

void record(Canvas& canvas, Point center, float s, Color ring, Color dot) {
    canvas.ring(center, 8.4f * s, kStroke * s, ring);
    canvas.circle(center, 4.4f * s, dot);
}

void pause(Canvas& canvas, Point center, float s, Color c) {
    for (const float x : {-3.6f, 3.6f}) {
        canvas.roundRect(Rect::around(center + Point{x, 0} * s, 3.6f * s, 13 * s), 1.2f * s, c);
    }
}

void refresh(Canvas& canvas, Point center, float s, Color c) {
    // Un tour presque complet, dont la flèche ferme l'ouverture en haut à droite.
    constexpr float kEnd = -0.6f;  // Radians, sens horaire depuis la droite.
    const float radius = 6.6f * s;
    canvas.arc(center, radius, kStroke * s, kEnd + 0.75f, 5.4f, c);
    const Point tip = center + Point{std::cos(kEnd), std::sin(kEnd)} * radius;
    canvas.line(tip, tip + Point{0.4f, -4.6f} * s, kStroke * s, c);
    canvas.line(tip, tip + Point{-4.6f, -0.2f} * s, kStroke * s, c);
}

void arrowDown(Canvas& canvas, Point center, float s, Color c) {
    const Point tip = center + Point{0, 3.3f * s};
    canvas.line(center - Point{0, 3.3f * s}, tip, kStroke * s, c);
    canvas.line(tip + Point{-2.8f, -2.8f} * s, tip, kStroke * s, c);
    canvas.line(tip + Point{2.8f, -2.8f} * s, tip, kStroke * s, c);
}

void backspace(Canvas& canvas, Point center, float s, Color c) {
    const auto at = [&](float x, float y) { return center + Point{x, y} * s; };
    const Point outline[] = {at(-9, 0), at(-4, -6), at(8, -6), at(8, 6), at(-4, 6), at(-9, 0)};
    for (int i = 0; i < 5; ++i) canvas.line(outline[i], outline[i + 1], kStroke * s, c);
    canvas.line(at(-0.5f, -2.5f), at(4.5f, 2.5f), kStroke * s, c);
    canvas.line(at(-0.5f, 2.5f), at(4.5f, -2.5f), kStroke * s, c);
}

void chevron(Canvas& canvas, Point center, float s, int direction, Color c) {
    const float x = 2.4f * s * static_cast<float>(direction);
    canvas.line(center + Point{-x, -4.8f * s}, center + Point{x, 0}, kStroke * s, c);
    canvas.line(center + Point{-x, 4.8f * s}, center + Point{x, 0}, kStroke * s, c);
}

}  // namespace helix::icons
