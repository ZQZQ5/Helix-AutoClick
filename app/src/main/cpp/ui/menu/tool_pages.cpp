#include "ui/menu/tool_pages.h"

namespace helix::menu {

std::vector<Row> CapturePage::rows(const UiState& state) {
    const Strings& t = state.strings;
    if (!state.canCapture) return {note(t(Text::CaptureNeedsNewerAndroid))};
    const int quality = state.config.captureQuality;
    const std::string percent = t.percent(quality);
    std::vector<Row> rows{
        toggle(t(Text::UseTool), state.config.tools.capture,
               [](Config& next, int on) { next.tools.capture = on != 0; }),
        slider(t(Text::Quality),
               quality >= kLossless ? t(Text::LosslessValue, percent) : percent,
               {kMinCaptureQuality, kLossless, 5}, quality,
               [](Config& next, int value) { next.captureQuality = value; }),
        note(t(Text::CaptureNote))};
    if (!state.config.tools.capture) rows.push_back(note(t(Text::ToolNote)));
    rows.push_back(note(t(Text::ProtectedNote)));
    return rows;
}

std::vector<Row> RecorderPage::rows(const UiState& state) {
    const Strings& t = state.strings;
    if (!state.canRecord) return {note(t(Text::RecorderNeedsNewerAndroid))};
    const Recording& recording = state.config.recording;
    // Dans l'ordre de Recording::quality, puis de l'énumération Sound.
    const std::vector<std::string> qualities{t(Text::QualityLight), t(Text::QualityNormal),
                                             t(Text::QualityHigh)};
    const std::vector<std::string> sounds{t(Text::SoundNone), t(Text::SoundApps),
                                          t(Text::SoundMicrophone)};
    std::vector<Row> rows{
        toggle(t(Text::UseTool), state.config.tools.recorder,
               [](Config& next, int on) { next.tools.recorder = on != 0; }),
        choice(t(Text::Quality), qualities, recording.quality,
               [](Config& next, int quality) { next.recording.quality = quality; }),
        choice(t(Text::FrameRate), {"30", "60"}, recording.smooth ? 1 : 0,
               [](Config& next, int smooth) { next.recording.smooth = smooth != 0; }),
        choice(t(Text::SoundLabel), sounds, static_cast<int>(recording.sound),
               [](Config& next, int sound) { next.recording.sound = static_cast<Sound>(sound); })};
    if (recording.sound == Sound::Apps) rows.push_back(note(t(Text::SoundAppsNote)));
    rows.push_back(note(t(Text::RecorderNote)));
    rows.push_back(note(t(Text::ProtectedNote)));
    return rows;
}

}  // namespace helix::menu
