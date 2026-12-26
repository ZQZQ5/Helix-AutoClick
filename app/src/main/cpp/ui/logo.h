#pragma once

#include "gfx/canvas.h"

namespace helix {

// Le logo Helix de helix.kim, au tracé de son favicon.svg, pour un fond sombre.
void drawLogo(Canvas& canvas, Rect area);
// Teinté : `amount` de 0, les couleurs d'origine, à 1, tout entier de cette couleur.
void drawLogo(Canvas& canvas, Rect area, Color tint, float amount);

// La version monumentale de la page d'accueil du site : tout en gris, seul le point s'allume.
// Le socle ne change jamais ; `u` : pixels par dp.
void drawHeroBase(Canvas& canvas, Rect area, float u);
// `lit` : 0 = éteint, 1 = allumé ; `boost` renforce le halo.
void drawHeroAccent(Canvas& canvas, Rect area, float lit, float boost, float u);

}  // namespace helix
