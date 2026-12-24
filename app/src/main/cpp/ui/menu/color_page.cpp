#include "ui/menu/color_page.h"
#include "ui/painter.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace helix::menu {
namespace {

constexpr Range kHueRange{0, 359, 1};
constexpr Range kPercentRange{0, 100, 1};

}  // namespace

std::uint32_t toRgb(Hsv hsv) {
    const float v = static_cast<float>(hsv.value) / 100;
    const float s = static_cast<float>(hsv.saturation) / 100;
    const auto channel = [&](float offset) {
        const float k = std::fmod(offset + static_cast<float>(hsv.hue) / 60, 6.f);
        const float c = v - v * s * std::max(0.f, std::min({k, 4 - k, 1.f}));
        return static_cast<std::uint32_t>(std::lround(c * 255));
    };
    return channel(5) << 16 | channel(3) << 8 | channel(1);
}

Hsv toHsv(std::uint32_t rgb, Hsv previous) {
    const int r = static_cast<int>(rgb >> 16 & 0xFF);
    const int g = static_cast<int>(rgb >> 8 & 0xFF);
    const int b = static_cast<int>(rgb & 0xFF);
    const int high = std::max({r, g, b});
    const int span = high - std::min({r, g, b});

    Hsv hsv = previous;
    hsv.value = (high * 100 + 127) / 255;
    if (high == 0) return hsv;
    hsv.saturation = (span * 100 + high / 2) / high;
    if (span == 0) return hsv;
    const float turn = high == r   ? static_cast<float>(g - b) / static_cast<float>(span)
                       : high == g ? static_cast<float>(b - r) / static_cast<float>(span) + 2
                                   : static_cast<float>(r - g) / static_cast<float>(span) + 4;
    hsv.hue = (static_cast<int>(std::lround(turn * 60)) + 360) % 360;
    return hsv;
}

std::vector<std::uint32_t> tintPalette() {
    return {std::begin(kCursorTints), std::end(kCursorTints)};
}

std::uint32_t ColorPage::mixed() const {
    const std::uint32_t rgb = toRgb(hsv_);
    // Le noir pur désigne le style d'origine : un noir choisi à la main est à peine plus clair.
    return spec_.mark && rgb == 0 ? 0x010101 : rgb;
}

std::vector<Row> ColorPage::rows(const UiState& state) {
    const Strings& t = state.strings;
    const std::uint32_t color = spec_.read(state.config);
    const bool original = spec_.mark && color == 0;
    if (color != mixed()) {
        // Changée ailleurs (palette, lecture à l'écran), ou page qui vient de s'ouvrir.
        hsv_ = toHsv(original ? kCursorTints[1] : color, hsv_);
    }

    Row sample = preview(color, original ? std::string() : hexCode(color));
    if (spec_.mark) sample.mark = spec_.mark(state.config);
    const std::vector<std::uint32_t> colors = tintPalette();
    Row tints = palette(colors, color, [this, colors](Config& next, int i) {
        spec_.store(next, colors[static_cast<std::size_t>(i)]);
    });
    tints.zeroIsOriginal = spec_.mark != nullptr;

    return {
        std::move(sample),
        std::move(tints),
        component(t(Text::Hue), std::to_string(hsv_.hue) + "°", kHueRange, &Hsv::hue),
        component(t(Text::Saturation), t.percent(hsv_.saturation), kPercentRange,
                  &Hsv::saturation),
        component(t(Text::Brightness), t.percent(hsv_.value), kPercentRange, &Hsv::value),
    };
}

Row ColorPage::component(std::string label, std::string shown, Range range, int Hsv::*part) {
    Row row = slider(std::move(label), std::move(shown), range, hsv_.*part,
                     [this, part](Config& next, int value) {
                         hsv_.*part = value;
                         spec_.store(next, mixed());
                     });
    // Le dégradé montre ce que donnerait chaque position ; celui des teintes reste vif.
    row.track = [hsv = part == &Hsv::hue ? Hsv{0, 100, 100} : hsv_, range, part](float at) {
        Hsv there = hsv;
        there.*part = range.min + static_cast<int>(std::lround(
                                      at * static_cast<float>(range.max - range.min)));
        return Color::hex(toRgb(there));
    };
    return row;
}

}  // namespace helix::menu
