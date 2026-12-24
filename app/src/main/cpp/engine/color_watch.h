#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

#include "core/config.h"
#include "engine/click_plan.h"

namespace helix {

// Une capture d'écran RGBA 8888, valable le temps de l'appel.
struct ScreenImage {
    const void* pixels = nullptr;
    int width = 0;
    int height = 0;
    std::size_t stride = 0;  // En octets.
};

struct ColorSample {
    int cursorId = 0;
    std::uint32_t rgb = 0;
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
    std::vector<ColorSample> sample(const ScreenImage& image) const;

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
