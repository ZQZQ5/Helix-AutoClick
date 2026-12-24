#pragma once

#include <vector>

#include "core/geometry.h"

namespace helix {

// Où poser un nouveau curseur : au plus près du centre, sans recouvrir un autre curseur ni le
// panneau. `spacing` : écart minimal entre deux curseurs, en pixels.
Point freeSpot(Size screen, float spacing, const std::vector<Point>& cursors, Rect panel);

}  // namespace helix
