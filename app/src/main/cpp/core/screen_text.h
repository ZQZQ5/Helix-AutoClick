#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/geometry.h"

namespace helix {

// Un mot lu à l'écran. Ceux d'une même ligne se suivent, dans l'ordre où on les lit.
struct Word {
    std::string text;
    Rect box;  // En pixels d'écran.
    int line = 0;
};
using Words = std::vector<Word>;

struct Piece {
    std::string text;
    Rect box;
};

// Une ligne de texte, et ce qui la compose : des mots, ou des nombres comme « 1 250 » entiers.
struct TextLine {
    Piece whole;
    std::vector<Piece> parts;
};

// Sans les lignes faites seulement de signes : il n'y aurait rien à chercher. La lecture colle souvent une
// étiquette à sa valeur, comme « Or:1250 » : elles sont séparées ici.
std::vector<TextLine> linesOf(const Words& words);

// Ce qui reste d'un texte une fois retiré ce qu'une lecture confond d'une fois sur l'autre : espaces,
// majuscules, accents, ponctuation, « O » et « 0 », « l », « I » et « 1 ». Deux textes se valent quand il
// en reste la même chose. Un chiffre n'en vaut jamais un autre : « Niveau 2 » n'est pas « Niveau 3 ».
std::string essence(std::string_view text);

// Où se trouve ce texte : des mots entiers, à la suite, sur une ligne. S'il y est plusieurs fois, le plus
// haut.
std::optional<Rect> findText(const Words& words, std::string_view wanted);

struct Number {
    double value = 0;
    std::size_t begin = 0;  // Sa place dans le texte, en octets.
    std::size_t end = 0;
};

// Les nombres d'un texte : « 1 250 », « 1,250 », « 3,5 », « 1.2K », « 35/50 » (qui en fait deux).
std::vector<Number> numbersIn(std::string_view text);

// Vrai pour « 1 250 » ou « Or : 1 250 » : un compteur, dont seule la valeur a un intérêt. Pas pour
// « Niveau 5 » ou « 3 coffres ».
bool isCounter(std::string_view text);

// Le nombre écrit à cet endroit de l'écran, même s'il a changé de longueur. Vide si on n'en lit aucun.
std::optional<double> numberAt(const Words& words, const Rect& zone);

}  // namespace helix
