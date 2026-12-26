#include "ui/menu/row_view.h"

#include "ui/icons.h"
#include "ui/menu/segments.h"

namespace helix::menu {
namespace {

// Cotes en dp.
constexpr float kInset = 6;  // De la carte à une ligne enfoncée.
constexpr float kSection = 42;
constexpr float kLine = 54;
constexpr float kNoteLeading = 19;
constexpr float kSegment = 36;
constexpr float kTouch = 40;  // Plus petite zone tactile.
constexpr float kSlider = 76;
constexpr float kTrack = 4;
constexpr float kKnob = 8;
constexpr float kSwatch = 12;  // Rayon.
constexpr float kPreview = 88;
constexpr float kPictureHeight = 112;  // Au plus.
constexpr float kButton = 46;
constexpr float kSwitchZone = 72;  // Interrupteur d'un SwitchLink, marge comprise.
constexpr float kMark = 36;  // Place d'une marque de curseur devant le libellé.

// En dessous, une couleur demande un texte blanc.
constexpr float kDarkFill = 0.45f;

using Kind = Row::Kind;

// Un titre ouvre un groupe, une note prolonge la ligne du dessus, un bouton se suffit.
bool needsDivider(Kind previous, Kind next) {
    if (next == Kind::Section) return true;
    return previous != Kind::Section && next != Kind::Note && next != Kind::Button;
}

// --- Mise en page -----------------------------------------------------------------------------

// À droite du libellé si tout y tient ; sinon dessous, sur autant de lignes qu'il faut.
void placeChoice(TextEngine& text, const Column& card, PlacedRow& placed) {
    const float u = card.u;
    const float left = card.x + kPadding * u;
    const float width = card.w - 2 * kPadding * u;
    const int count = static_cast<int>(placed.row.options.size());

    float segment = kTouch * u;
    for (const std::string& option : placed.row.options) {
        const TextStyle style = theme::strong(13 * card.su);
        segment = std::max(segment, text.mask(option, style).advance + 22 * u);
    }
    const float label = text.mask(placed.row.label, theme::body(15 * card.su)).advance;
    const float inlineWidth = segment * static_cast<float>(count);

    if (label + 14 * u + inlineWidth <= width) {
        const float middle = placed.rect.center().y;
        placed.columns = count;
        placed.control = {left + width - inlineWidth, middle - kSegment / 2 * u, inlineWidth,
                          kSegment * u};
        for (int i = 0; i < count; ++i) {
            // La zone tactile prend toute la hauteur de la ligne.
            const Rect box = cell(placed.control, count, 1, i);
            placed.zones.push_back({box.x, placed.rect.y, box.w, placed.rect.h});
        }
        return;
    }
    // Un libellé un peu long se réduit : mieux que deux lignes pour deux ou trois choix.
    const bool oneLine = static_cast<float>(count) * std::min(segment, 88 * u) <= width;
    placed.columns = oneLine ? count : std::max(1, static_cast<int>(width / segment));
    const int lines = gridRows(placed.row.options.size(), placed.columns);
    placed.control = {left, placed.rect.y + 38 * u, width, static_cast<float>(lines) * kTouch * u};
    placed.rect.h = placed.control.bottom() + 14 * u - placed.rect.y;
    for (int i = 0; i < count; ++i) {
        placed.zones.push_back(cell(placed.control, placed.columns, lines, i));
    }
}

// Les pastilles des bords sont alignées sur le texte ; leurs zones débordent dans la marge.
void placePalette(const Column& card, PlacedRow& placed) {
    const float u = card.u;
    const float span = card.w - 2 * (kPadding + kSwatch) * u;
    const int count = static_cast<int>(placed.row.colors.size());
    int columns = count;
    for (int lines = 2; columns > 1 && span / static_cast<float>(columns - 1) < kTouch * u - 0.5f;
         ++lines) {
        columns = (count + lines - 1) / lines;
    }
    const float pitch = columns > 1 ? span / static_cast<float>(columns - 1) : span;
    const int lines = gridRows(placed.row.colors.size(), columns);
    const Rect grid{card.x + (kPadding + kSwatch) * u - pitch / 2, placed.rect.y + 8 * u,
                    pitch * static_cast<float>(columns), static_cast<float>(lines) * 44 * u};
    placed.rect.h = grid.h + 16 * u;
    for (int i = 0; i < count; ++i) {
        const Rect box = cell(grid, columns, lines, i);
        const float width = std::min(box.w, 48 * u);  // Ne sort jamais de la carte.
        placed.zones.push_back(Rect::around(box.center(), width, box.h));
    }
}

void place(TextEngine& text, const Column& card, PlacedRow& placed, float y) {
    const float u = card.u;
    const Rect inner{card.x + kPadding * u, y, card.w - 2 * kPadding * u, 0};
    const Row& row = placed.row;
    // La ligne entière se touche, jusqu'à quelques dp du bord de la carte.
    placed.rect = {card.x + kInset * u, y, card.w - 2 * kInset * u,
                   std::max(kLine * u, 36 * card.su)};
    switch (row.kind) {
        case Kind::Section: placed.rect.h = std::max(kSection * u, 34 * card.su); break;
        case Kind::Note:
            placed.lines = text.wrap(row.label, theme::body(13 * card.su), inner.w);
            placed.rect.h =
                static_cast<float>(placed.lines.size()) * kNoteLeading * card.su + 16 * u;
            break;
        case Kind::Link:
            if (row.action) placed.zones = {placed.rect};
            break;
        case Kind::Switch: placed.zones = {placed.rect}; break;
        case Kind::SwitchLink: {
            const float open = placed.rect.w - kSwitchZone * u;
            placed.zones = {{placed.rect.x, y, open, placed.rect.h},
                            {placed.rect.x + open, y, placed.rect.w - open, placed.rect.h}};
            break;
        }
        case Kind::Choice: placeChoice(text, card, placed); break;
        case Kind::Slider: {
            placed.rect.h = kSlider * u;
            placed.control = {inner.x + kKnob * u, y + 52 * u, inner.w - 2 * kKnob * u, kTrack * u};
            const float top = y + 32 * u;
            placed.zones = {{placed.rect.x, top, placed.rect.w, placed.rect.bottom() - top}};
            break;
        }
        case Kind::Palette: placePalette(card, placed); break;
        case Kind::Preview:
            placed.rect.h = kPreview * u;
            placed.control = {inner.x, y + 14 * u, inner.w, (kPreview - 28) * u};
            break;
        case Kind::Picture: {
            // Entière, sans jamais être agrandie : à l'écran, elle a cette taille-là.
            const Size size{static_cast<float>(row.picture->width),
                            static_cast<float>(row.picture->height)};
            const float scale = std::min({1.f, inner.w / size.w, kPictureHeight * u / size.h});
            const Size shown{size.w * scale, size.h * scale};
            placed.control = {inner.x + (inner.w - shown.w) / 2, y + 14 * u, shown.w, shown.h};
            placed.rect.h = shown.h + 28 * u;
            break;
        }
        case Kind::Button:
            placed.rect.h = (kButton + 18) * u;
            placed.control = {inner.x, y + 8 * u, inner.w, kButton * u};
            placed.zones = {placed.control};
            break;
    }
}

// --- Dessin -----------------------------------------------------------------------------------

// La ligne sans ses marges : du début du libellé au bord droit des valeurs.
Rect content(const PlacedRow& placed, float u) {
    const float margin = (kPadding - kInset) * u;
    const float left = placed.rect.x + margin;
    return {left, placed.rect.y, placed.rect.right() - margin - left, placed.rect.h};
}

// Sans son numéro : le titre ou le libellé voisin le donne déjà.
void drawMark(const Painter& p, Point center, float scale, CursorMark mark) {
    mark.number = 0;
    drawCursorMark(p.canvas, p.text, center, scale * p.u, mark, 0, 0);
}

// Le libellé, précédé de la marque du curseur s'il y en a une, dans ce que `area` laisse libre.
void drawLabel(const Painter& p, const Row& row, Rect area) {
    if (row.mark) {
        drawMark(p, {area.x + 12 * p.u, area.center().y}, 0.95f, *row.mark);
        area.x += kMark * p.u;
        area.w -= kMark * p.u;
    }
    p.label(row.label, theme::body(15 * p.su), area, theme::kText);
}

void drawNote(const Painter& p, const PlacedRow& placed) {
    Rect line = content(placed, p.u);
    line.h = kNoteLeading * p.su;
    for (const std::string& words : placed.lines) {
        p.label(words, theme::body(13 * p.su), line, theme::kTextDim);
        line.y += line.h;
    }
}

void drawLink(const Painter& p, const PlacedRow& placed) {
    const float u = p.u;
    const Row& row = placed.row;
    const Rect area = content(placed, u);
    const float middle = area.center().y;
    float right = area.right();

    if (row.refreshes) {
        icons::refresh(p.canvas, {right - 8 * u, middle}, u, theme::kTextDim);
        right -= 26 * u;
    } else if (row.action) {
        icons::chevron(p.canvas, {right - 3 * u, middle}, 0.9f * u, 1, theme::kTextDim);
        right -= 16 * u;
    }
    if (!row.value.empty()) {
        const TextStyle style = theme::mono(14 * p.su);
        const float width = std::min(p.text.mask(row.value, style).advance, area.w * 0.6f);
        p.label(row.value, style, {right - width, area.y, width, area.h}, theme::kTextDim,
                Align::Right);
        right -= width + 10 * u;
    }
    if (row.swatch) {
        const Point center{right - 9 * u, middle};
        p.canvas.circle(center, 9 * u, Color::hex(*row.swatch));
        p.canvas.ring(center, 9 * u, hairline(u), theme::kLineStrong);
        right -= 28 * u;
    }
    drawLabel(p, row, {area.x, area.y, right - area.x - 4 * u, area.h});
}

void drawSwitch(const Painter& p, const PlacedRow& placed, float on) {
    const Rect area = content(placed, p.u);
    const Rect track = switchTrack(area.right(), area.center().y, p.u);
    p.toggle(track, on);
    drawLabel(p, placed.row, {area.x, area.y, track.x - area.x - 12 * p.u, area.h});
}

void drawSwitchLink(const Painter& p, const PlacedRow& placed, float on) {
    const float u = p.u;
    const Rect area = content(placed, u);
    const float middle = area.center().y;
    const float edge = placed.zones[1].x;
    p.toggle(switchTrack(area.right(), middle, u), on);
    // Un filet sépare ce qui ouvre de ce qui bascule.
    p.canvas.roundRect({std::round(edge), middle - 11 * u, hairline(u), 22 * u}, 0,
                       theme::kLineStrong);
    icons::chevron(p.canvas, {edge - 15 * u, middle}, 0.9f * u, 1, theme::kTextDim);
    p.label(placed.row.label, theme::body(15 * p.su),
            {area.x, area.y, edge - 28 * u - area.x, area.h},
            mix(theme::kTextDim, theme::kText, on));
}

void drawChoice(const Painter& p, const PlacedRow& placed, int pressed) {
    Rect area = content(placed, p.u);
    if (placed.control.y < area.y + 20 * p.u) {
        area.w = placed.control.x - area.x - 8 * p.u;  // Choix à droite du libellé.
    } else {
        area.h = placed.control.y - area.y;  // Choix dessous.
    }
    drawLabel(p, placed.row, area);
    drawSegments(p, placed.control, placed.columns, placed.row.options, placed.row.current,
                 pressed);
}

void drawSlider(const Painter& p, const PlacedRow& placed, bool pressed) {
    const float u = p.u;
    const Row& row = placed.row;
    const Rect& track = placed.control;
    const Rect head{track.x - kKnob * u, placed.rect.y + 6 * u, track.w + 2 * kKnob * u, 32 * u};
    const float width = p.text.mask(row.value, theme::mono(14 * p.su)).advance;
    p.label(row.value, theme::mono(14 * p.su), head, theme::kTextDim, Align::Right);
    drawLabel(p, row, {head.x, head.y, head.w - width - 12 * u, head.h});

    const float t = clampSafe(static_cast<float>(row.current - row.range.min) /
                                  static_cast<float>(row.range.max - row.range.min),
                              0, 1);
    if (row.track) {
        const Rect band = Rect::around(track.center(), track.w + kKnob * u, 8 * u);
        p.canvas.circle({band.x, band.center().y}, band.h / 2, row.track(0));
        p.canvas.circle({band.right(), band.center().y}, band.h / 2, row.track(1));
        const float step = std::max(1.f, std::floor(u));
        for (float x = std::round(band.x); x < band.right(); x += step) {
            p.canvas.roundRect({x, band.y, step, band.h}, 0,
                               row.track(clampSafe((x - track.x) / track.w, 0, 1)));
        }
    } else {
        const Rect rail{head.x, track.y, head.w, track.h};
        p.canvas.roundRect(rail, rail.h / 2, theme::kSurface3);
        p.canvas.roundRect({rail.x, rail.y, kKnob * u + track.w * t, rail.h}, rail.h / 2,
                           theme::kBlueHigh);
    }
    const Point knob{track.x + track.w * t, track.center().y};
    const float radius = (pressed ? kKnob + 2 : kKnob) * u;
    p.canvas.circle(knob, radius + 2 * u, theme::kSurface);
    p.canvas.circle(knob, radius, theme::kWhite);
}

void drawPalette(const Painter& p, const PlacedRow& placed, int pressed) {
    const float u = p.u;
    const Row& row = placed.row;
    for (int i = 0; i < static_cast<int>(row.colors.size()); ++i) {
        const Point center = placed.zones[static_cast<std::size_t>(i)].center();
        const std::uint32_t rgb = row.colors[static_cast<std::size_t>(i)];
        if (row.zeroIsOriginal && rgb == 0) {
            // Le style d'origine : anneau blanc, point bleu.
            p.canvas.ring(center, (kSwatch - 1) * u, 1.6f * u, theme::kWhite);
            p.canvas.circle(center, 2.8f * u, theme::kBlue);
        } else {
            p.canvas.circle(center, kSwatch * u, Color::hex(rgb));
            p.canvas.ring(center, (kSwatch - 0.5f) * u, hairline(u), theme::kWhite.fade(0.14f));
        }
        if (i == row.current || i == pressed) {
            p.canvas.ring(center, (kSwatch + 4) * u, 1.8f * u,
                          i == row.current ? theme::kBlueHigh : theme::kLineStrong);
        }
    }
}

void drawPreview(const Painter& p, const PlacedRow& placed) {
    const Row& row = placed.row;
    const Rect& band = placed.control;
    const Color fill = row.mark ? theme::kBackground : Color::hex(row.swatch.value_or(0));
    p.framed(band, theme::kRadiusLg, fill);
    if (row.mark) drawMark(p, band.center(), 1.5f, *row.mark);
    p.label(row.value, theme::mono(14 * p.su), {band.x, band.y, band.w - 14 * p.u, band.h},
            row.mark                      ? theme::kTextDim
            : luminance(fill) < kDarkFill ? theme::kWhite
                                          : theme::kBackground,
            Align::Right);
}

void drawPicture(const Painter& p, const PlacedRow& placed) {
    const Row& row = placed.row;
    const Rect& r = placed.control;
    const float radius = std::min(theme::kRadiusMd * p.u, std::min(r.w, r.h) / 4);
    p.canvas.picture(row.picture->pixels.data(), row.picture->width, row.picture->height, r, radius);
    p.canvas.roundRectOutline(r, radius, hairline(p.u), theme::kWhite.fade(0.2f));
    if (!row.showsClick) return;
    const Point at{r.x + row.clickAt.x * r.w, r.y + row.clickAt.y * r.h};
    p.canvas.ring(at, 9 * p.u, 4 * p.u, theme::kBackground.fade(0.7f));
    p.canvas.ring(at, 9 * p.u, 2 * p.u, theme::kWhite);
    p.canvas.circle(at, 2.8f * p.u, theme::kBlueHigh);
}

// Sans rouge dans la palette du site, le second appui passe au blanc : impossible à confondre.
void drawButton(const Painter& p, const PlacedRow& placed, const RowLook& look) {
    const Row& row = placed.row;
    const Color ink = theme::kText.fade(row.enabled ? 1.f : 0.3f);
    if (look.armed) {
        p.framed(placed.control, theme::kRadiusLg, theme::kText, theme::kText);
    } else {
        p.framed(placed.control, theme::kRadiusLg,
                 look.pressed >= 0 ? theme::kSurface3 : theme::kSurface2);
    }
    p.label(look.armed ? row.confirm : row.label, theme::strong(14.5f * p.su),
            placed.control.inset(8 * p.u), look.armed ? theme::kBackground : ink, Align::Center);
}

}  // namespace

void PlacedRow::shift(Point by) {
    rect = shifted(rect, by);
    control = shifted(control, by);
    for (Rect& zone : zones) zone = shifted(zone, by);
}

std::vector<PlacedRow> placeRows(TextEngine& text, const Column& card, std::vector<Row> rows) {
    std::vector<PlacedRow> all;
    all.reserve(rows.size());
    float y = 0;
    for (Row& row : rows) {
        PlacedRow placed;
        placed.divided = !all.empty() && needsDivider(all.back().row.kind, row.kind);
        placed.row = std::move(row);
        place(text, card, placed, y);
        y = placed.rect.bottom();
        all.push_back(std::move(placed));
    }
    return all;
}

void drawRow(const Painter& p, const PlacedRow& placed, const RowLook& look) {
    const float u = p.u;
    const Row& row = placed.row;
    const Rect area = content(placed, u);
    if (placed.divided && row.kind == Kind::Section) {
        p.divider(0, area.y, static_cast<float>(p.canvas.width()));
    } else if (placed.divided) {
        p.divider(area.x, area.y, area.w);
    }
    if (look.pressed >= 0 && (row.kind == Kind::Link || row.switches())) {
        const Rect zone = placed.zones[static_cast<std::size_t>(look.pressed)];
        p.canvas.roundRect(zone.inset(3 * u), theme::kRadiusMd * u, theme::kSurface2);
    }
    switch (row.kind) {
        case Kind::Section:
            p.label(row.label, theme::tag(12 * p.su),
                    {area.x, area.y + 8 * u, area.w, area.h - 8 * u}, theme::kTextDim);
            break;
        case Kind::Note: drawNote(p, placed); break;
        case Kind::Link: drawLink(p, placed); break;
        case Kind::Switch: drawSwitch(p, placed, look.on); break;
        case Kind::SwitchLink: drawSwitchLink(p, placed, look.on); break;
        case Kind::Choice: drawChoice(p, placed, look.pressed); break;
        case Kind::Slider: drawSlider(p, placed, look.pressed >= 0); break;
        case Kind::Palette: drawPalette(p, placed, look.pressed); break;
        case Kind::Preview: drawPreview(p, placed); break;
        case Kind::Picture: drawPicture(p, placed); break;
        case Kind::Button: drawButton(p, placed, look); break;
    }
}

}  // namespace helix::menu
