#pragma once

#include <cstdint>
#include <string>

#include "gfx/canvas.h"
#include "gfx/text.h"
#include "ui/theme.h"

// Les éléments de dessin communs à l'écran principal, au panneau et au menu.
namespace helix {

inline Rect shifted(Rect r, Point by) { return {r.x + by.x, r.y + by.y, r.w, r.h}; }

// Épaisseur d'un filet : des pixels entiers, au moins un.
float hairline(float u);

std::string hexCode(std::uint32_t rgb);  // « #6B84FF »

// Clarté d'une couleur, de 0 à 1, telle que l'œil la perçoit.
float luminance(Color c);

// Place d'un interrupteur dont on connaît le bord droit et l'axe.
Rect switchTrack(float right, float middle, float u);

// Réduit un texte trop large, sans descendre sous `smallest`. Par étapes : la largeur ne suit
// pas exactement la taille, arrondie par le système.
TextStyle fitted(TextEngine& text, const std::string& value, TextStyle style, float maxWidth,
                 float smallest);

struct Painter {
    // Plus petite taille d'un libellé, en fraction de la normale. En dessous, il est coupé.
    static constexpr float kSmallest = 0.8f;

    Canvas& canvas;
    TextEngine& text;
    float u;   // Pixels par dp.
    float su;  // Idem pour le texte, avec la taille de police choisie par l'utilisateur.

    void divider(float x, float y, float w) const;
    // `radius` en dp.
    void framed(Rect r, float radius, Color fill, Color line = theme::kLineStrong) const;
    // `on` : 0 = éteint, 1 = allumé.
    void toggle(Rect track, float on) const;
    // Le bouton bleu du site. `size` : du texte, en sp.
    void primary(Rect r, const std::string& value, float size, bool pressed) const;
    // Centré en hauteur dans `box`. Trop long, il est d'abord réduit, puis coupé.
    void label(const std::string& value, TextStyle style, Rect box, Color color,
               Align align = Align::Left) const;
};

}  // namespace helix
