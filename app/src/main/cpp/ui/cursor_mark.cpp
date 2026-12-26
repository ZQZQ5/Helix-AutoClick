#include "ui/cursor_mark.h"

#include <algorithm>
#include <string>

#include "ui/painter.h"

namespace helix {
namespace {

// Cotes en dp. Même agrandi et numéroté, le dessin tient dans un carré de 48 dp.
constexpr float kRadius = 11;
constexpr float kRunningShrink = 3;  // En marche, il cache moins ce qu'il y a dessous.
constexpr float kGrabbedGrowth = 3;
constexpr float kStroke = 1.6f;
constexpr float kRim = 1;
constexpr float kDot = 2.5f;
constexpr float kCustomDot = 3.2f;  // Plus grand : il montre parfois une couleur à reconnaître.

constexpr float kFadedAlpha = 0.45f;

// Plus sévère que pour un texte sur un aplat : le point bleu d'origine garde un liseré sombre.
bool isDark(Color c) { return luminance(c) < 0.3f; }

// Un liseré opposé à la couleur qu'il borde : lisible sur fond clair comme sur fond sombre.
Color rimOf(Color c) { return (isDark(c) ? theme::kWhite : theme::kBackground).fade(0.7f); }

void drawRing(Canvas& canvas, Point center, float radius, float width, bool segmented, Color c) {
    if (!segmented) {
        canvas.ring(center, radius, width, c);
        return;
    }
    constexpr float kQuarter = 1.5707963f;
    constexpr float kSweep = 0.95f;  // Laisse un vide net entre deux arcs, bouts arrondis compris.
    for (int i = 0; i < 4; ++i) {
        const float middle = kQuarter * (static_cast<float>(i) + 0.5f);
        canvas.arc(center, radius, width, middle - kSweep / 2, kSweep, c);
    }
}

// Le numéro, contre l'anneau en haut à droite. `reach` : du centre au bord de l'anneau.
void drawNumber(Canvas& canvas, TextEngine& text, Point center, float reach, float u,
                const CursorMark& mark, float alpha) {
    constexpr float kHeight = 11;
    constexpr float kSize = 8.5f;
    constexpr float kPadding = 2;
    constexpr float kGap = 0.3f;
    // Plus haut que la diagonale : la place d'un deuxième chiffre, vers la droite.
    constexpr Point kDirection{0.62f, -0.785f};

    const std::string label = std::to_string(mark.number);
    const TextStyle style = theme::tag(kSize * u);
    const float h = kHeight * u;
    const float w = std::max(h, text.mask(label, style).advance + 2 * kPadding * u);
    const Point corner = center + kDirection * (reach + h / 2 + kGap * u) - Point{h / 2, h / 2};
    const Rect pill{corner.x, corner.y, w, h};

    canvas.roundRect(pill.inset(-0.8f * u), h, rimOf(mark.ring).fade(alpha));
    canvas.roundRect(pill, h / 2, mark.ring.fade(alpha));
    const Color ink = isDark(mark.ring) ? theme::kWhite : theme::kBackground;
    // Le chiffre n'est jamais estompé : on doit pouvoir lire lequel est désactivé.
    text.draw(canvas, label, style, pill.center() + Point{0, 0.365f * kSize * u}, ink,
              Align::Center);
}

}  // namespace

CursorMark markOf(const Cursor& cursor, const Config& config) {
    CursorMark mark;
    mark.ring = cursor.tint != 0 ? Color::hex(cursor.tint) : theme::kWhite;
    mark.dot = cursor.watch.rule != ScreenRule::Off ? Color::hex(cursor.watch.rgb) : theme::kBlue;
    mark.segmented = cursor.customised();
    mark.faded = !cursor.enabled;
    mark.number = config.cursors.size() > 1 ? config.numberOf(cursor.id) : 0;
    return mark;
}

void drawCursorMark(Canvas& canvas, TextEngine& text, Point center, float u,
                    const CursorMark& mark, float running, float grabbed) {
    const float alpha = mark.faded ? kFadedAlpha : 1.f;
    // Le centre se vide dès le début de la transition : l'écran peut y être lu aussitôt.
    const float inside = alpha * std::max(0.f, 1 - 4 * running);
    const float radius = (kRadius - kRunningShrink * running + kGrabbedGrowth * grabbed) * u;
    const float rimWidth = (kStroke + 2 * kRim) * u;

    // Entre quatre arcs, ce fond déborderait dans les vides.
    if (!mark.segmented) canvas.circle(center, radius, theme::kBackground.fade(0.28f * inside));
    drawRing(canvas, center, radius, rimWidth, mark.segmented, rimOf(mark.ring).fade(alpha));
    drawRing(canvas, center, radius, kStroke * u, mark.segmented, mark.ring.fade(alpha));

    const float dot = mark.segmented ? kCustomDot : kDot;
    canvas.circle(center, (dot + kRim) * u, rimOf(mark.dot).fade(inside));
    canvas.circle(center, dot * u, mark.dot.fade(inside));

    if (mark.number > 0) drawNumber(canvas, text, center, radius + rimWidth / 2, u, mark, alpha);
}

void drawSwipeEnd(Canvas& canvas, TextEngine& text, Point center, float u, const CursorMark& mark,
                  Point direction, float running, float grabbed) {
    const float alpha = mark.faded ? kFadedAlpha : 1.f;
    const float radius = (kRadius - kRunningShrink * running + kGrabbedGrowth * grabbed) * u;
    const float rimWidth = (kStroke + 2 * kRim) * u;
    canvas.circle(center, radius, theme::kBackground.fade(0.55f * alpha));
    canvas.ring(center, radius, rimWidth, rimOf(mark.ring).fade(alpha));
    canvas.ring(center, radius, kStroke * u, mark.ring.fade(alpha));

    const float far = length(direction);
    const Point ahead = far > 0 ? direction * (1 / far) : Point{0, -1};
    const Point side{-ahead.y, ahead.x};
    const float reach = radius * 0.45f;
    const Point tip = center + ahead * reach;
    const Color ink = mark.ring.fade(alpha);
    canvas.line(center - ahead * reach, tip, kStroke * u, ink);
    canvas.line(tip - (ahead - side) * (reach * 0.8f), tip, kStroke * u, ink);
    canvas.line(tip - (ahead + side) * (reach * 0.8f), tip, kStroke * u, ink);

    if (mark.number > 0) drawNumber(canvas, text, center, radius + rimWidth / 2, u, mark, alpha);
}

}  // namespace helix
