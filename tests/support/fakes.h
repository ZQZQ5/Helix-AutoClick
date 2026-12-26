#pragma once

// Ce qui remplace Android et le contrôleur, dans les tests comme dans l'aperçu.

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

#include "app/platform.h"
#include "gfx/text.h"
#include "ui/home_view.h"
#include "ui/update_dialog.h"
#include "ui/view.h"

namespace helix::testing {

// Ne fait rien de ce que les vues demandent. En hériter pour n'écrire que ce qu'on observe.
struct NoActions : Actions {
    void installUpdate() override {}
    void dismissUpdate() override {}
    void showUpdate() override {}
    void searchUpdate() override {}
    void addGeneralConfig() override {}
    void removeConfig(int) override {}
    void toggleOverlay() override {}
    void toggleRunning() override {}
    void toggleCompact() override {}
    void openServiceSettings() override {}
    void openAppInfo() override {}
    void movePanel(Point) override {}
    void dropPanel() override {}
    void addCursor() override {}
    void removeCursor(int) override {}
    void moveCursor(int, Point) override {}
    void moveSwipeEnd(int, Point) override {}
    void dropCursor(int) override {}
    void takeColorUnder(int) override {}
    void openColorPicker(ConditionRef) override {}
    void closeColorPicker(std::optional<ColorPick>) override {}
    void takeScreenshot() override {}
    void toggleRecording() override {}
    void togglePause() override {}
    void chooseImage(ConditionRef) override {}
    void closeImagePicker(std::optional<ImagePick>) override {}
    void choosePlace(int) override {}
    void chooseText(ConditionRef) override {}
    void closeTextPicker(std::optional<Piece>) override {}
    void testWatch(ConditionRef) override {}
    void testScenario(int) override {}
    void openMenu() override {}
    void openToolMenu(Tool) override {}
    void openCursorMenu(int) override {}
    void closeMenu() override {}
    void applyConfig(const Config&, bool) override {}
};

// Un Android 11 qui accepte tout et ne fait rien.
struct NoPlatform : Platform {
    bool dispatchGesture(const Gesture&) override { return true; }
    std::size_t maxStrokes() const override { return kMaxStrokes; }
    void directClick(const DirectClick&) override {}
    void setNodeAccess(bool) override {}
    void callBack() override {}
    void syncWindows() override {}
    void requestFrame(SurfaceId) override {}
    bool canCaptureScreen() const override { return true; }
    void watchScreen(bool) override {}
    void captureForPick(bool) override {}
    void takeScreenshot(int) override {}
    bool canRecordScreen() const override { return true; }
    void startRecording(const Recording&) override {}
    void stopRecording() override {}
    void pauseRecording(bool) override {}
    void openServiceSettings() override {}
    bool mayBlockAccess() const override { return true; }
    void openAppInfo() override {}
    void hapticTick() override {}
    void openHome() override {}
    void watchApps(bool) override {}
    void askAppInFront() override {}
    Version appVersion() const override { return {0, 1, 0}; }
    void checkForUpdate() override {}
    void installUpdate(const Release&) override {}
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

// Centres des boutons du panneau, tous les outils présents, en dp depuis le coin de sa fenêtre.
namespace panel {
inline constexpr Point kLogo{36, 32};
inline constexpr Point kRun{36, 84};
inline constexpr Point kCapture{36, 135};
inline constexpr Point kRecord{36, 181};
inline constexpr Point kPause{36, 227};    // Pendant une vidéo seulement ;
inline constexpr Point kFilming{0, 46};    // les suivants descendent d'autant.
inline constexpr Point kSettings{36, 227};
inline constexpr Point kHide{36, 272};
}  // namespace panel

// Où toucher l'écran principal quand `release` est proposée, en pixels. De seconds écrans, dans
// le même état et animations coupées, le disent.
namespace update {

struct Announcement {
    Point close;
    Point action;  // Bouton, ou avancement une fois lancée.
};
inline Announcement announcement(const Metrics& metrics, const Config& config,
                                 const Release& release, Insets insets = {}) {
    UpdateFlow flow(NoPlatform().appVersion());
    flow.found(release);
    const Strings strings(config.language);
    const UiState state{true, false, false, true, config, strings, &flow};
    NoActions silent;
    TextEngine text(std::make_unique<BlockText>());
    UpdateDialog twin(text, silent);
    twin.follow(state);
    const UpdateDialog::Layout layout = twin.layout(metrics, insets, state);
    return {layout.close.center(), layout.action.center()};
}

// Le bouton permanent, une fois l'annonce fermée : `config` doit porter le refus. Trouvé en
// appuyant de haut en bas, la mise en page de l'accueil n'étant pas publique.
inline Point line(const Metrics& metrics, const Config& config, const Release& release,
                  bool serviceReady = true, Insets insets = {}) {
    struct Probe final : NoActions {
        int installs = 0;
        void installUpdate() override { ++installs; }
    } probe;
    UpdateFlow flow(NoPlatform().appVersion());
    flow.found(release);
    const Strings strings(config.language);
    const UiState state{serviceReady, false, false, true, config, strings, &flow};
    TextEngine text(std::make_unique<BlockText>());
    HomeView twin(text, probe);
    twin.setInsets(insets);
    const float x = insets.left + 60 * metrics.density;
    float top = -1;
    float bottom = -1;
    for (float y = 0; y < metrics.size.h; y += 2 * metrics.density) {
        const int before = probe.installs;
        for (const TouchAction action : {TouchAction::Down, TouchAction::Up}) {
            twin.touch({action, {x, y}, {x, y}}, metrics, state);
        }
        if (probe.installs == before) continue;
        if (top < 0) top = y;
        bottom = y;
    }
    return {x, (top + bottom) / 2};
}

}  // namespace update

}  // namespace helix::testing
