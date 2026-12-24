#pragma once

// Ce qui remplace Android et le contrôleur, dans les tests comme dans l'aperçu.

#include <algorithm>
#include <cmath>
#include <string>

#include "app/platform.h"
#include "gfx/text.h"
#include "ui/view.h"

namespace helix::testing {

// Ne fait rien de ce que les vues demandent. En hériter pour n'écrire que ce qu'on observe.
struct NoActions : Actions {
    void toggleOverlay() override {}
    void toggleRunning() override {}
    void toggleCompact() override {}
    void openServiceSettings() override {}
    void movePanel(Point) override {}
    void dropPanel() override {}
    void addCursor() override {}
    void removeCursor(int) override {}
    void moveCursor(int, Point) override {}
    void dropCursor(int) override {}
    void openColorPicker(int) override {}
    void closeColorPicker(std::optional<std::uint32_t>) override {}
    void openMenu() override {}
    void openCursorMenu(int) override {}
    void closeMenu() override {}
    void applyConfig(const Config&, bool) override {}
};

// Un Android 11 qui accepte tout et ne fait rien.
struct NoPlatform : Platform {
    bool dispatchGesture(const Gesture&) override { return true; }
    std::size_t maxStrokes() const override { return kMaxStrokes; }
    void syncWindows() override {}
    void requestFrame(SurfaceId) override {}
    bool canCaptureScreen() const override { return true; }
    void watchScreen(bool) override {}
    void captureForPick() override {}
    void openServiceSettings() override {}
    void hapticTick() override {}
};

// Un pavé plein par lettre, plus large que les vraies : le pire cas pour ce qui doit tenir dans
// sa place ou rester libre, et un débordement se voit au pixel près.
class BlockText final : public TextRasterizer {
    TextMask rasterize(const std::string& utf8, TextStyle style) override {
        const auto letters = std::count_if(utf8.begin(), utf8.end(),
                                           [](char c) { return (c & 0xC0) != 0x80; });
        TextMask mask;
        mask.advance = static_cast<float>(letters) * style.size * 0.6f;
        mask.width = static_cast<int>(std::ceil(mask.advance));
        mask.height = static_cast<int>(std::ceil(style.size));
        mask.baseline = static_cast<int>(style.size * 0.85f);
        mask.coverage.assign(static_cast<std::size_t>(mask.width * mask.height), 255);
        return mask;
    }
};

// Centres des boutons du panneau, en dp depuis le coin de sa fenêtre.
namespace panel {
inline constexpr Point kLogo{36, 32};
inline constexpr Point kRun{36, 84};
inline constexpr Point kSettings{36, 135};
inline constexpr Point kHide{36, 180};
}  // namespace panel

}  // namespace helix::testing
