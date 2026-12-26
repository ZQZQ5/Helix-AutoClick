#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace helix {

// Un morceau d'écran gardé pour être retrouvé plus tard. Pixels RGBA 8888, comme ceux d'une capture.
struct Picture {
    int width = 0;
    int height = 0;
    std::vector<std::uint32_t> pixels;

    const std::uint32_t* row(int y) const {
        return pixels.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
    }
};

// Plus petit côté d'une image à chercher, en pixels : en dessous, trop de choses se ressemblent.
inline constexpr int kMinPicture = 24;

// Format propre à Helix, sans perte ni compression : ces images font quelques centaines de Ko.
bool savePicture(const Picture& picture, const std::string& path);
std::optional<Picture> loadPicture(const std::string& path);

}  // namespace helix
