#pragma once

#include "core/geometry.h"
#include "gfx/canvas.h"

namespace helix {

// Le chemin d'un glissement, entre ses deux bouts, en pixels d'écran.
struct Trajectory {
    Point from;
    Point to;
    Color color;
};

// Des points, de plus en plus nets vers l'arrivée. Ils laissent libre la place des deux bouts, donc
// aussi le point où l'écran est lu pour une condition de couleur. `u` : pixels par dp.
void drawTrajectory(Canvas& canvas, const Trajectory& path, float u);

}  // namespace helix
