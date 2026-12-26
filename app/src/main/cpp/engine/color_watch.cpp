#include "engine/color_watch.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace helix {
namespace {

constexpr int kBytesPerPixel = 4;
constexpr int kReach = 1;  // Un pixel de chaque côté du centre : un carré de 3 × 3.

int channel(std::uint32_t rgb, int shift) { return static_cast<int>(rgb >> shift & 0xFF); }

// Indice du pixel qui contient `v`, ramené dans l'image.
int pixelIndex(float v, int count) {
    return static_cast<int>(clampSafe(v, 0, static_cast<float>(count - 1)));
}

}  // namespace

bool matches(std::uint32_t rgb, std::uint32_t wanted, int tolerancePercent) {
    int gap = 0;
    for (const int shift : {16, 8, 0}) {
        gap = std::max(gap, std::abs(channel(rgb, shift) - channel(wanted, shift)));
    }
    return gap * 100 <= tolerancePercent * 255;
}

bool fits(const ScreenCondition& wanted, const ScreenSample& seen) {
    const bool is = wanted.rule == ScreenRule::Is;
    switch (wanted.target) {
        case Target::Color: return matches(seen.rgb, wanted.rgb, wanted.tolerance) == is;
        case Target::Image: return (seen.score * 100 >= static_cast<float>(wanted.likeness)) == is;
        case Target::Text: break;
    }
    if (!wanted.readsNumber) return (seen.score > 0.5f) == is;
    if (!seen.number) return false;  // Illisible : ne rien faire, dans un sens comme dans l'autre.
    const auto limit = static_cast<double>(wanted.limit);
    return is ? *seen.number >= limit : *seen.number <= limit;
}

std::uint32_t colorAt(const ScreenImage& image, Point at) {
    if (!image.readable()) return 0;
    const int cx = pixelIndex(at.x, image.width);
    const int cy = pixelIndex(at.y, image.height);
    const auto* bytes = static_cast<const std::uint8_t*>(image.pixels);

    std::uint32_t sum[3] = {};
    std::uint32_t count = 0;
    for (int y = std::max(0, cy - kReach); y <= std::min(image.height - 1, cy + kReach); ++y) {
        const std::uint8_t* row = bytes + static_cast<std::size_t>(y) * image.stride;
        for (int x = std::max(0, cx - kReach); x <= std::min(image.width - 1, cx + kReach); ++x) {
            const std::uint8_t* pixel = row + x * kBytesPerPixel;
            for (int c = 0; c < 3; ++c) sum[c] += pixel[c];
            ++count;
        }
    }
    const auto average = [&](int c) { return (sum[c] + count / 2) / count; };
    return average(0) << 16 | average(1) << 8 | average(2);
}

void ColorWatch::setPlan(const ClickPlan& plan, Size screen) {
    std::vector<Watched> watched;
    for (const CursorPlan& cursor : plan) {
        if (cursor.watch.active() && cursor.watch.target == Target::Color) {
            watched.push_back({cursor.id, cursor.at});
        }
    }
    std::lock_guard lock(mutex_);
    watched_ = std::move(watched);
    screen_ = screen;
}

std::vector<ScreenSample> ColorWatch::sample(const ScreenImage& image) const {
    if (!image.readable()) return {};
    std::lock_guard lock(mutex_);
    if (static_cast<float>(image.width) != screen_.w ||
        static_cast<float>(image.height) != screen_.h) {
        return {};
    }
    std::vector<ScreenSample> samples;
    samples.reserve(watched_.size());
    for (const Watched& w : watched_) samples.push_back({w.cursorId, colorAt(image, w.at), 0, {}});
    return samples;
}

}  // namespace helix
