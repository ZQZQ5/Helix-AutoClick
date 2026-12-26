#pragma once

#include <cstddef>

namespace helix {

// Une capture d'écran RGBA 8888, valable le temps de l'appel.
struct ScreenImage {
    const void* pixels = nullptr;
    int width = 0;
    int height = 0;
    std::size_t stride = 0;  // En octets.

    bool readable() const { return pixels != nullptr && width > 0 && height > 0; }
};

}  // namespace helix
