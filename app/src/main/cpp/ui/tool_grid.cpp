#include "ui/tool_grid.h"

#include <span>

#include "ui/icons.h"

namespace helix {
namespace {

// Cotes en dp.
constexpr float kGap = 12;
constexpr float kShortest = 124;    // En dessous, mieux vaut moins de lignes.
constexpr float kWidest = 220;
constexpr float kTallest = 1.35f;   // En fraction de la largeur.
constexpr float kFullWidth = 140;   // Une carte plus petite réduit son contenu.
constexpr float kFullHeight = 118;
constexpr float kSmallestScale = 0.62f;
constexpr float kPad = 14;
constexpr float kIconBox = 40;
constexpr float kName = 22;    // Hauteur de ligne.
constexpr float kDetail = 18;  // Idem.
constexpr float kGearTouch = 46;

struct Shape {
    int columns;
    int rows;
};
// Du plus complet au plus serré.
constexpr Shape kTall[] = {{2, 3}, {2, 2}, {3, 1}};
constexpr Shape kWide[] = {{3, 2}, {3, 1}};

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
        if (index < kTools.size()) {
            next.tool = kTools[index];
            const float touch = std::min({kGearTouch * u, card.w / 2, card.h / 2});
            next.settings = {next.rect.right() - touch, next.rect.bottom() - touch, touch, touch};
        }
        l.cards.push_back(next);
    }
    return l;
}

ToolGrid::Target ToolGrid::hit(const Layout& layout, Point p) {
    for (const Card& card : layout.cards) {
        if (card.tool && card.rect.contains(p)) return {card.tool, card.settings.contains(p)};
    }
    return {};
}

bool ToolGrid::supports(const UiState& state, Tool tool) {
    switch (tool) {
        case Tool::Capture: return state.canCapture;
        case Tool::Recorder: return state.canRecord;
        case Tool::Clicker: break;
    }
    return true;
}

bool ToolGrid::draw(const Painter& p, const Layout& layout, const Target& pressed,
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
            drawCard(inside, card, pressed, state);
        } else {
            drawEmpty(p, card.rect);
        }
    }
    return moving;
}

// Une trame de points, comme sur le site : la place est prise, mais rien n'y est encore.
void ToolGrid::drawEmpty(const Painter& p, Rect card) {
    p.canvas.dotGrid(card.inset(8 * p.u), 12 * p.u, p.u, theme::kWhite.fade(0.07f));
    p.canvas.roundRectOutline(card, theme::kRadiusXl * p.u, hairline(p.u), theme::kLine);
}

std::array<ToolGrid::Detail, 2> ToolGrid::details(Tool tool, const UiState& state) {
    const Strings& t = state.strings;
    const Config& config = state.config;
    if (!supports(state, tool)) {
        return {Detail{t(Text::NeedsAndroid, tool == Tool::Capture ? "11" : "10")}, Detail{}};
    }
    switch (tool) {
        case Tool::Capture: return {Detail{"PNG"}, Detail{t(Text::Lossless)}};
        case Tool::Recorder: {
            const Text sound = config.recording.sound == Sound::Apps         ? Text::WithAppSound
                               : config.recording.sound == Sound::Microphone ? Text::WithMicrophone
                                                                             : Text::WithoutSound;
            const Detail rate = state.recorder.recording()
                                    ? Detail{t(Text::InProgress), theme::kRed}
                                    : Detail{t(Text::FrameRateValue,
                                               config.recording.smooth ? "60" : "30")};
            return {rate, Detail{t(sound)}};
        }
        case Tool::Clicker: break;
    }
    const std::size_t cursors = config.cursors.size();
    const Detail count = state.running
                             ? Detail{t(Text::InProgress), theme::kBlueHigh}
                             : Detail{cursors == 1 ? std::string(t(Text::OneCursor))
                                                   : t(Text::ManyCursors, std::to_string(cursors))};
    return {count, Detail{t.wait(config.timing.interval, config.timing.intervalSpread)}};
}

void ToolGrid::drawCard(const Painter& p, const Card& card, const Target& pressed,
                        const UiState& state) const {
    const Tool tool = *card.tool;
    const auto index = static_cast<std::size_t>(
        std::find(kTools.begin(), kTools.end(), tool) - kTools.begin());
    const float on = on_[index].value();
    const float ink = supports(state, tool) ? 1.f : 0.45f;
    const float u = p.u;
    const Rect& r = card.rect;
    const bool held = pressed.tool == tool && !pressed.settings;

    const Color rest = held ? theme::kSurface2 : theme::kSurface;
    p.framed(r, theme::kRadiusXl, mix(rest, mix(rest, theme::kBlue, 0.13f), on),
             mix(theme::kLineStrong, theme::kBlue, on));

    // En haut : l'icône, et l'interrupteur en face.
    const Rect box{r.x + kPad * u, r.y + kPad * u, kIconBox * u, kIconBox * u};
    p.canvas.roundRect(box, theme::kRadiusLg * u, mix(theme::kSurface3, theme::kBlue, on));
    const Color icon = mix(theme::kTextDim, theme::kWhite, on).fade(ink);
    switch (tool) {
        case Tool::Clicker: icons::clicker(p.canvas, box.center(), 1.1f * u, icon); break;
        case Tool::Capture: icons::camera(p.canvas, box.center(), 1.1f * u, icon); break;
        case Tool::Recorder:
            // Sur le bleu, le point rouge se perdrait : tout blanc, comme les autres.
            icons::record(p.canvas, box.center(), 1.1f * u, icon,
                          mix(theme::kRed, theme::kWhite, on).fade(ink));
            break;
    }
    p.toggle(switchTrack(r.right() - kPad * u, box.center().y, u), on);

    // En bas : le nom, puis ce qui est réglé, tant qu'il y a la place.
    const float name = kName * p.su;
    const float detail = kDetail * p.su;
    const float room = r.bottom() - 11 * u - (box.bottom() + 8 * u);
    const int lines = std::clamp(static_cast<int>((room - name) / detail), 0, 2);
    Rect line{box.x, r.bottom() - 11 * u - name - static_cast<float>(lines) * detail,
              r.w - 2 * kPad * u, name};
    if (lines == 0) line.w -= 26 * u;  // La roue crantée est à côté.
    p.label(state.strings(nameOf(tool)), theme::strong(15.5f * p.su), line,
            mix(theme::kTextDim, theme::kText, std::max(on, 0.6f)).fade(ink));
    line.y += name;
    line.h = detail;
    line.w = r.right() - (kPad + 26) * u - line.x;
    const std::array<Detail, 2> about = details(tool, state);
    for (int i = 0; i < lines; ++i) {
        const Detail& next = about[static_cast<std::size_t>(i)];
        p.label(next.text, theme::body(13 * p.su), line, next.color);
        line.y += detail;
    }

    const Point gear{r.right() - (kPad + 8) * u, r.bottom() - (kPad + 8) * u};
    const bool opening = pressed.tool == tool && pressed.settings;
    icons::gear(p.canvas, gear, u, opening ? theme::kText : theme::kTextDim);
}

}  // namespace helix
