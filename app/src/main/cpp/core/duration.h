#pragma once

#include <cstdint>
#include <string>

namespace helix {

enum class Unit { Milliseconds = 0, Seconds = 1, Minutes = 2, Hours = 3 };
inline constexpr Unit kLastUnit = Unit::Hours;

// Une durée et l'unité dans laquelle l'utilisateur l'a saisie, pour la réafficher telle quelle.
struct Duration {
    std::int64_t ms = 0;
    Unit unit = Unit::Milliseconds;

    friend bool operator==(const Duration&, const Duration&) = default;
};

// 999 999 heures et des poussières : la plus grande durée que le clavier permet de saisir.
inline constexpr std::int64_t kMaxDurationMs = 1'000'000LL * 3'600'000LL;

std::int64_t millisPer(Unit unit);
const char* unitLabel(Unit unit);  // « ms », « s », « min », « h » : pareil en français et en anglais.

// « 1,5 » : la valeur dans son unité, trois décimales au plus, sans zéros inutiles.
std::string formatNumber(Duration duration, char decimalSeparator);
// « 0:07 », « 12:34 », « 1:02:03 ».
std::string clockTime(int seconds);
// Lit une saisie comme « 1,5 » ou « 1.5 ». Une saisie vide vaut 0. Plafonnée à kMaxDurationMs.
Duration parseDuration(const std::string& text, Unit unit);

}  // namespace helix
