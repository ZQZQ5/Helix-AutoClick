#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

#include "core/config.h"
#include "engine/click_plan.h"
#include "engine/screen_image.h"

namespace helix {

// Ce qu'une capture montre à un curseur : une couleur, ou la meilleure ressemblance avec son image.
struct ScreenSample {
    int cursorId = 0;
    std::uint32_t rgb = 0;
    float score = 0;  // De 0 à 1.
    Point at{};       // Où cliquer sur cette image, en pixels d'écran.
};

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
