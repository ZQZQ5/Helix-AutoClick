#include "core/picture.h"

#include <cstring>
#include <fstream>

namespace helix {
namespace {

constexpr char kMagic[4] = {'H', 'X', 'I', '1'};
constexpr std::uint32_t kMaxSide = 8192;

struct Header {
    char magic[4];
    std::uint32_t width;
    std::uint32_t height;
};

}  // namespace

bool savePicture(const Picture& picture, const std::string& path) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    Header header{{}, static_cast<std::uint32_t>(picture.width),
                  static_cast<std::uint32_t>(picture.height)};
    std::memcpy(header.magic, kMagic, sizeof kMagic);
    out.write(reinterpret_cast<const char*>(&header), sizeof header);
    out.write(reinterpret_cast<const char*>(picture.pixels.data()),
              static_cast<std::streamsize>(picture.pixels.size() * sizeof(std::uint32_t)));
    out.flush();
    return static_cast<bool>(out);
}

std::optional<Picture> loadPicture(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    Header header{};
    if (!in.read(reinterpret_cast<char*>(&header), sizeof header)) return std::nullopt;
    if (std::memcmp(header.magic, kMagic, sizeof kMagic) != 0) return std::nullopt;
    if (header.width == 0 || header.height == 0 || header.width > kMaxSide ||
        header.height > kMaxSide) {
        return std::nullopt;
    }
    Picture picture{static_cast<int>(header.width), static_cast<int>(header.height), {}};
    picture.pixels.resize(std::size_t{header.width} * header.height);
    in.read(reinterpret_cast<char*>(picture.pixels.data()),
            static_cast<std::streamsize>(picture.pixels.size() * sizeof(std::uint32_t)));
    if (!in) return std::nullopt;
    return picture;
}

}  // namespace helix
