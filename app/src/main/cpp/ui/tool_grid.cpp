#include "ui/tool_grid.h"

#include <span>

namespace helix {
namespace {

// Cotes en dp.
constexpr float kGap = 12;
constexpr float kShortest = 124;    // En dessous, mieux vaut moins de lignes.
constexpr float kWidest = 220;
constexpr float kTallest = 1.35f;   // En fraction de la largeur.
constexpr float kFullWidth = 132;   // Une carte plus petite réduit son contenu.
constexpr float kFullHeight = 146;
constexpr float kSmallestScale = 0.6f;

// Le contenu, empilé et centré.
constexpr float kIcon = 52;
constexpr float kIconGap = 17;
constexpr float kName = 22;    // Hauteur de ligne.
constexpr float kStatus = 20;  // Idem.
constexpr float kDot = 3;      // Rayon.
constexpr float kDotGap = 7;
constexpr float kStroke = 2.4f;

constexpr Color kLitLine = Color::hex(0x3A3A40);
constexpr Color kAsleep = Color::hex(0x85858E);  // Éteint, mais encore lisible sur le noir.
constexpr Color kAsleepDot = Color::hex(0x52525B);

struct Shape {
    int columns;
    int rows;
};
// Du plus complet au plus serré.
constexpr Shape kTall[] = {{2, 3}, {2, 2}, {3, 1}};
constexpr Shape kWide[] = {{3, 2}, {3, 1}};

// En un mot : les cartes sont étroites.
Text shortName(Tool tool) {
    return tool == Tool::Capture    ? Text::CaptureShort
           : tool == Tool::Recorder ? Text::RecorderShort
                                    : Text::Clicker;
}

}  // namespace

ToolGrid::Layout ToolGrid::place(Rect area, float u, bool wide) {
    const float gap = kGap * u;
    const std::span<const Shape> shapes = wide ? std::span<const Shape>(kWide) : kTall;
    Shape shape = shapes.back();
    Size card;
    for (const Shape& next : shapes) {
        shape = next;
        const auto columns = static_cast<float>(next.columns);
        const auto rows = static_cast<float>(next.rows);
        card.w = std::min((area.w - gap * (columns - 1)) / columns, kWidest * u);
        card.h = std::min((area.h - gap * (rows - 1)) / rows, card.w * kTallest);
        if (card.h >= kShortest * u) break;
    }
    Layout l;
    l.scale = std::min({1.f, card.w / (kFullWidth * u), card.h / (kFullHeight * u)});
    l.fits = l.scale >= kSmallestScale;
    if (card.w <= 0 || card.h <= 0) return l;
    for (int i = 0; i < shape.columns * shape.rows; ++i) {
        Card next;
        next.rect = {area.x + static_cast<float>(i % shape.columns) * (card.w + gap),
                     area.y + static_cast<float>(i / shape.columns) * (card.h + gap), card.w,
                     card.h};
        const auto index = static_cast<std::size_t>(i);
        if (index < kTools.size()) next.tool = kTools[index];
        l.cards.push_back(next);
    }
    return l;
}

std::optional<Tool> ToolGrid::hit(const Layout& layout, Point p) {
    for (const Card& card : layout.cards) {
        if (card.rect.contains(p)) return card.tool;
    }
    return std::nullopt;
}

bool ToolGrid::supports(const UiState& state, Tool tool) {
    switch (tool) {
        case Tool::Capture: return state.canCapture;
        case Tool::Recorder: return state.canRecord;
        case Tool::Clicker: break;
    }
    return true;
}

bool ToolGrid::draw(const Painter& p, const Layout& layout, std::optional<Tool> pressed, float held,
                    const UiState& state, float dt) {
    bool moving = false;
    for (std::size_t i = 0; i < kTools.size(); ++i) {
        on_[i].to(state.config.tools.uses(kTools[i]) && supports(state, kTools[i]) ? 1.f : 0.f);
        if (first_ || !state.animate) {
            on_[i].snap(on_[i].target());
        } else {
            on_[i].step(dt);
        }
        moving = moving || on_[i].moving();
    }
    first_ = false;
    // Le contenu suit la taille des cartes, pas leurs bords.
    const Painter inside{p.canvas, p.text, p.u * layout.scale, p.su * layout.scale};
    for (const Card& card : layout.cards) {
        if (card.tool) {
            const float glow = card.tool == pressed ? 0.35f + 0.65f * std::min(held, 1.f) : 0.f;
            drawCard(inside, card, glow, state);
        } else {
            p.canvas.roundRectOutline(card.rect, theme::kRadiusXl * p.u, hairline(p.u),
                                      theme::kSurface2);
        }
    }
    return moving;
}

ToolGrid::Status ToolGrid::statusOf(Tool tool, const UiState& state) {
    const Strings& t = state.strings;
    if (!supports(state, tool)) {
        return {t(Text::NeedsAndroid, tool == Tool::Capture ? "11" : "10"), kAsleepDot};
    }
    if (!state.config.tools.uses(tool)) return {t(Text::ToolOff), kAsleepDot};
    if (tool == Tool::Clicker && state.running) return {t(Text::InProgress), theme::kBlueHigh};
    if (tool == Tool::Recorder && state.recorder.paused()) {
        return {t(Text::OnPause), theme::kAmber};
    }
    if (tool == Tool::Recorder && state.recorder.filming()) {
        return {t(Text::InProgress), theme::kRed};
    }
    return {t(Text::ToolOn), theme::kGreen};
}

// Au trait, dans un carré de kIcon. `s` : pixels par dp.
void ToolGrid::drawIcon(Canvas& canvas, Tool tool, Point center, float s, Color ink, float on) {
    const float half = kIcon / 2 - kStroke / 2;
    switch (tool) {
        case Tool::Clicker:
            canvas.ring(center, half * s, kStroke * s, ink);
            canvas.circle(center, 7 * s, ink);
            break;
        case Tool::Recorder:
            canvas.ring(center, half * s, kStroke * s, ink);
            canvas.circle(center, 13 * s, mix(mix(kAsleep, theme::kRed, 0.55f), theme::kRed, on));
            break;
        case Tool::Capture: {
            // Les quatre coins d'un viseur.
            const float side = half - 1;
            constexpr float kArm = 11;
            for (const float x : {-1.f, 1.f}) {
                for (const float y : {-1.f, 1.f}) {
                    const Point corner = center + Point{x * side, y * side} * s;
                    canvas.line(corner, corner - Point{x * kArm, 0} * s, kStroke * s, ink);
                    canvas.line(corner, corner - Point{0, y * kArm} * s, kStroke * s, ink);
                }
            }
            canvas.ring(center, 9 * s, kStroke * s, ink);
            break;
        }
    }
}

void ToolGrid::drawCard(const Painter& p, const Card& card, float glow,
                        const UiState& state) const {
    const Tool tool = *card.tool;
    const auto index = static_cast<std::size_t>(
        std::find(kTools.begin(), kTools.end(), tool) - kTools.begin());
    const float on = on_[index].value();
    const float u = p.u;
    const Rect& r = card.rect;

    const Color fill = mix(theme::kBackground, theme::kSurface, on);
    p.framed(r, theme::kRadiusXl, mix(fill, theme::kSurface3, glow),
             mix(mix(theme::kLine, kLitLine, on), theme::kTextDim, glow * 0.4f));

    const float name = kName * p.su;
    const float status = kStatus * p.su;
    const float height = (kIcon + kIconGap) * u + name + status;
    float y = r.center().y - height / 2;
    const Color ink = mix(kAsleep, theme::kText, on);
    drawIcon(p.canvas, tool, {r.center().x, y + kIcon / 2 * u}, u, ink, on);
    y += (kIcon + kIconGap) * u;
    const float margin = 8 * u;
    p.label(state.strings(shortName(tool)), theme::strong(16 * p.su),
            {r.x + margin, y, r.w - 2 * margin, name}, ink, Align::Center);
    y += name;

    // Le point et l'état sont centrés ensemble.
    const Status now = statusOf(tool, state);
    const float lead = (2 * kDot + kDotGap) * u;
    const float room = r.w - 2 * margin - lead;
    const TextStyle style = fitted(p.text, now.text, theme::body(13 * p.su), room,
                                   Painter::kSmallest * 13 * p.su);
    const float width = std::min(room, p.text.mask(now.text, style).advance);
    const float left = r.center().x - (lead + width) / 2;
    p.canvas.circle({left + kDot * u, y + status / 2}, kDot * u, now.dot);
    p.label(now.text, style, {left + lead, y, width + 1, status}, theme::kTextDim);
}

}  // namespace helix
