#pragma once

#include "gfx/canvas.h"
#include "gfx/text.h"

// La direction artistique de helix.kim : mêmes valeurs que les variables CSS du site.
namespace helix::theme {

inline constexpr Color kBackground = Color::hex(0x0D0D0E);   // --bg
inline constexpr Color kSurface = Color::hex(0x151516);      // --surface
inline constexpr Color kSurface2 = Color::hex(0x1B1B1D);     // --surface-2
inline constexpr Color kSurface3 = Color::hex(0x242427);     // --surface-3
inline constexpr Color kLine = Color::hex(0x222225);         // --line
inline constexpr Color kLineStrong = Color::hex(0x2D2D31);   // --line-strong
inline constexpr Color kText = Color::hex(0xF4F4F5);         // --text
inline constexpr Color kTextDim = Color::hex(0xA1A1AA);      // --text-dim
inline constexpr Color kWhite = Color::hex(0xFFFFFF);        // --brand-white
inline constexpr Color kBlue = Color::hex(0x3D5AFE);         // --blue
inline constexpr Color kBlueHigh = Color::hex(0x6B84FF);     // --blue-hi
inline constexpr Color kBlueLow = Color::hex(0x2F48E0);      // --blue-lo
inline constexpr Color kGreen = Color::hex(0x22C55E);        // « Disponible », sur le site.
inline constexpr Color kAmber = Color::hex(0xF5A524);        // Vidéo en pause.
inline constexpr Color kRed = Color::hex(0xFF4B5C);          // Enregistrement en cours, échec.

// Arrondis, en dp.
inline constexpr float kRadiusMd = 8;   // Petits boutons.
inline constexpr float kRadiusLg = 10;  // Cartes et boutons.
inline constexpr float kRadiusXl = 14;  // Panneaux flottants.

// Tailles en pixels.
inline TextStyle display(float size) { return {size, Font::SemiBold, -0.035f}; }
inline TextStyle strong(float size) { return {size, Font::SemiBold, -0.005f}; }
inline TextStyle body(float size) { return {size, Font::Regular, 0}; }
inline TextStyle mono(float size) { return {size, Font::Mono, 0}; }
inline TextStyle tag(float size) { return {size, Font::MonoSemiBold, 0.02f}; }

}  // namespace helix::theme
