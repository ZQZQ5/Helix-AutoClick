#include "ui/menu/segments.h"

namespace helix::menu {

Rect cell(Rect group, int columns, int rows, int index) {
    const float w = group.w / static_cast<float>(columns);
    const float h = group.h / static_cast<float>(rows);
    return {group.x + static_cast<float>(index % columns) * w,
            group.y + static_cast<float>(index / columns) * h, w, h};
}

int gridRows(std::size_t count, int columns) {
    return (static_cast<int>(count) + columns - 1) / columns;
}

void drawSegments(const Painter& p, Rect group, int columns,
                  const std::vector<std::string>& options, int selected, int pressed) {
    p.framed(group, theme::kRadiusMd, theme::kSurface2);
    // La même taille partout, décidée par le libellé le plus long.
    TextStyle style = theme::strong(13 * p.su);
    const float smallest = Painter::kSmallest * style.size;
    const float width = group.w / static_cast<float>(columns) - 10 * p.u;
    for (const std::string& option : options) {
        style = fitted(p.text, option, style, width, smallest);
    }
    const int lines = gridRows(options.size(), columns);
    for (int i = 0; i < static_cast<int>(options.size()); ++i) {
        const Rect box = cell(group, columns, lines, i);
        if (i == selected || i == pressed) {
            p.canvas.roundRect(box.inset(3 * p.u), 6 * p.u,
                               i == selected ? theme::kBlue : theme::kSurface3);
        }
        p.label(options[static_cast<std::size_t>(i)], style, box.inset(5 * p.u),
                i == selected ? theme::kWhite : theme::kTextDim, Align::Center);
    }
}

}  // namespace helix::menu
