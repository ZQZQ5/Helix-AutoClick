#pragma once

#include <string>
#include <vector>

#include "ui/painter.h"

namespace helix::menu {

// Case `index` d'une grille ; sert à dessiner comme à toucher.
Rect cell(Rect group, int columns, int rows, int index);
int gridRows(std::size_t count, int columns);

// Un choix segmenté, sur plusieurs lignes s'il a plus d'options que de colonnes.
void drawSegments(const Painter& p, Rect group, int columns,
                  const std::vector<std::string>& options, int selected, int pressed);

}  // namespace helix::menu
