#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <vector>

#include "core/config.h"
#include "engine/click_plan.h"
#include "engine/screen_image.h"

namespace helix {

// Ce que vaut une capture. Plus long que l'intervalle entre deux, 1010 ms sous Android 11
// (ScreenCapture.java).
inline constexpr Millis kReadingLifetime{1500};

// Ce qu'une capture montre à un curseur : une couleur, la meilleure ressemblance avec son image, si son
// texte est là (1 ou 0), ou un nombre.
struct ScreenSample {
    int cursorId = 0;
    std::uint32_t rgb = 0;
    float score = 0;  // De 0 à 1.
    Point at{};       // Où cliquer sur cette image ou ce texte, en pixels d'écran.
    std::optional<double> number{};
};

// Seul endroit où se décide si une capture remplit une condition active.
bool fits(const ScreenCondition& wanted, const ScreenSample& seen);

// Écart maximal par composante, comparé à la tolérance.
bool matches(std::uint32_t rgb, std::uint32_t wanted, int tolerancePercent);

// Moyenne d'un petit carré autour du point, pour ignorer le bruit de l'image.
std::uint32_t colorAt(const ScreenImage& image, Point at);

// Lit sur les captures la couleur sous chaque curseur qui en dépend.
// setPlan() vient du thread principal, sample() du thread de capture.
class ColorWatch {
public:
    // `screen` : l'écran pour lequel les positions du plan ont été calculées.
    void setPlan(const ClickPlan& plan, Size screen);
    // Vide si l'image n'a pas la taille de cet écran : elle date d'avant ou d'après une rotation.
    std::vector<ScreenSample> sample(const ScreenImage& image) const;

private:
    struct Watched {
        int cursorId;
        Point at;
    };
    mutable std::mutex mutex_;
    std::vector<Watched> watched_;
    Size screen_{};
};

}  // namespace helix
