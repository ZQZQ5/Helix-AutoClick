#include "core/video_plan.h"

#include <algorithm>
#include <cmath>

namespace helix {
namespace {

// Par qualité : plus petit côté de l'image (0 : celui de l'écran), et bits par pixel affiché.
struct Quality {
    int shortSide;
    float bitsPerPixel;
};
constexpr Quality kQualities[] = {{720, 0.07f}, {1080, 0.10f}, {0, 0.15f}};

constexpr float kMinBitrate = 2'000'000;
constexpr float kMaxBitrate = 50'000'000;

VideoFormat format(Size screen, Quality quality, int fps, int multiple) {
    const float shortSide = std::min(screen.w, screen.h);
    const float scale = quality.shortSide > 0
                            ? std::min(1.f, static_cast<float>(quality.shortSide) / shortSide)
                            : 1.f;
    const auto side = [&](float pixels) {
        const int whole = static_cast<int>(std::lround(pixels * scale));
        return std::max(multiple, whole / multiple * multiple);
    };
    VideoFormat out{side(screen.w), side(screen.h), fps, 0};
    const float pixelRate = static_cast<float>(out.width) * static_cast<float>(out.height) *
                            static_cast<float>(fps);
    out.bitrate = static_cast<int>(
        std::clamp(pixelRate * quality.bitsPerPixel, kMinBitrate, kMaxBitrate));
    return out;
}

}  // namespace

std::vector<VideoFormat> videoFormats(Size screen, const Recording& options) {
    std::vector<VideoFormat> formats;
    if (screen.w < 1 || screen.h < 1) return formats;
    for (int quality = std::clamp(options.quality, 0, 2); quality >= 0; --quality) {
        for (const int fps : options.smooth ? std::vector{60, 30} : std::vector{30}) {
            // Certains encodeurs n'acceptent que des côtés multiples de 16.
            for (const int multiple : {2, 16}) {
                const VideoFormat next = format(screen, kQualities[quality], fps, multiple);
                if (std::find(formats.begin(), formats.end(), next) == formats.end()) {
                    formats.push_back(next);
                }
            }
        }
    }
    return formats;
}

}  // namespace helix
