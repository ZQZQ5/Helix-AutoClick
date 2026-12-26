#include "ui/logo.h"

#include "ui/theme.h"

namespace helix {
namespace {

// Coordonnées du fichier d'origine ; le logo y occupe 299 x 346, centré en (255,5 ; 255).
constexpr Point kCenter{255.5f, 255.f};
constexpr float kWidth = 299;
constexpr float kHeight = 346;
constexpr float kRadius = 35;
constexpr Point kStrandA[] = {{186, 117}, {297, 232}};
constexpr Point kStrandB[] = {{210, 276}, {326, 393}};
constexpr Point kDot{141, 209};
constexpr Point kAccent{370, 303};

struct Placement {
    Point center;
    float scale;

    explicit Placement(Rect area)
        : center(area.center()), scale(std::min(area.w / kWidth, area.h / kHeight)) {}
    Point operator()(Point p) const { return center + (p - kCenter) * scale; }
};

void drawPieces(Canvas& canvas, const Placement& at, float inset, Color c) {
    const float radius = kRadius * at.scale - inset;
    canvas.line(at(kStrandA[0]), at(kStrandA[1]), 2 * radius, c);
    canvas.line(at(kStrandB[0]), at(kStrandB[1]), 2 * radius, c);
    canvas.circle(at(kDot), radius, c);
}

}  // namespace

void drawLogo(Canvas& canvas, Rect area) { drawLogo(canvas, area, theme::kWhite, 0); }

void drawLogo(Canvas& canvas, Rect area, Color tint, float amount) {
    const Placement at(area);
    drawPieces(canvas, at, 0, mix(theme::kWhite, tint, amount));
    canvas.circle(at(kAccent), kRadius * at.scale, mix(theme::kBlue, tint, amount));
}

void drawHeroBase(Canvas& canvas, Rect area, float u) {
    const Placement at(area);
    // Le site l'affiche à 80 % d'opacité : ces teintes sont le résultat sur son fond.
    const Color fill = mix(theme::kBackground, theme::kSurface3, 0.8f);
    const Color edge = mix(theme::kBackground, theme::kLineStrong, 0.8f);
    const float border = 1.2f * u;
    drawPieces(canvas, at, 0, edge);
    drawPieces(canvas, at, border, fill);
    canvas.circle(at(kAccent), kRadius * at.scale, edge);
    canvas.circle(at(kAccent), kRadius * at.scale - border, fill);
}

void drawHeroAccent(Canvas& canvas, Rect area, float lit, float boost, float u) {
    if (lit <= 0) return;
    const Placement at(area);
    const Point dot = at(kAccent);
    const float radius = kRadius * at.scale;
    canvas.glow(dot, 1.4f * radius + (16 + 10 * boost) * u,
                theme::kBlue.fade((0.55f + 0.35f * boost) * lit));
    canvas.circle(dot, radius, theme::kBlueHigh.fade(lit * (0.82f + 0.18f * boost)));
}

}  // namespace helix
