#pragma once

#include "gfx/canvas.h"

// Icônes au trait, dans l'esprit de celles de helix.kim. `s` : pixels par dp.
namespace helix::icons {

void gear(Canvas& canvas, Point center, float s, Color c);
void cross(Canvas& canvas, Point center, float s, Color c);
void check(Canvas& canvas, Point center, float s, Color c);
void camera(Canvas& canvas, Point center, float s, Color c);
void record(Canvas& canvas, Point center, float s, Color ring, Color dot);
void pause(Canvas& canvas, Point center, float s, Color c);
void refresh(Canvas& canvas, Point center, float s, Color c);
void arrowDown(Canvas& canvas, Point center, float s, Color c);
void backspace(Canvas& canvas, Point center, float s, Color c);
// `direction` : -1 vers la gauche, +1 vers la droite.
void chevron(Canvas& canvas, Point center, float s, int direction, Color c);

}  // namespace helix::icons
