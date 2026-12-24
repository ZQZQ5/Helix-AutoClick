#pragma once

#include "core/config.h"
#include "gfx/text.h"

namespace helix {

// L'apparence d'un curseur, partagée par sa fenêtre flottante et par le menu.
//  - d'origine : anneau blanc, point bleu ;
//  - personnalisé (Cursor::customised()) : anneau en quatre arcs, à sa couleur ;
//  - condition de couleur : le point central montre la couleur surveillée.
struct CursorMark {
    Color ring;
    Color dot;
    bool segmented = false;
    bool faded = false;  // Curseur désactivé.
    int number = 0;      // 0 = pas de numéro, quand il n'y a qu'un curseur.
};

CursorMark markOf(const Cursor& cursor, const Config& config);

// `u` : pixels par dp. `running` et `grabbed` vont de 0 à 1.
// À running == 1 le centre doit rester entièrement transparent sur un rayon d'au moins 4 dp :
// c'est là que l'écran est lu pour les conditions de couleur.
void drawCursorMark(Canvas& canvas, TextEngine& text, Point center, float u,
                    const CursorMark& mark, float running, float grabbed);

// L'arrivée d'un glissement : une flèche dans son sens, au numéro et à la couleur de son curseur.
void drawSwipeEnd(Canvas& canvas, TextEngine& text, Point center, float u, const CursorMark& mark,
                  Point direction, float running, float grabbed);

// Couleurs proposées pour un curseur, en 0xRRGGBB. La première, 0, est le style d'origine.
inline constexpr std::uint32_t kCursorTints[] = {0x000000, 0x6B84FF, 0x22C55E, 0xF5A524,
                                                 0xF75A75, 0xC084FC, 0x22D3EE, 0xF4F4F5};

}  // namespace helix
