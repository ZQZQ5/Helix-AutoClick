#pragma once

#include <vector>

#include "ui/animation.h"
#include "ui/view.h"

namespace helix {

// Le panneau flottant : logo, un bouton par outil, réglages, masquer.
// Un appui sur le logo le replie en une pastille ; le glisser le déplace.
// Une flèche au coin annonce une nouvelle version, et un point mène à la roue crantée.
class PanelView {
public:
    PanelView(TextEngine& text, Actions& actions) : text_(text), actions_(actions) {}

    // Pixels par dp du panneau, réduits si l'écran est trop court pour lui.
    // `filming` : une vidéo est commencée, un bouton de plus la met en pause.
    static float unit(Size screen, float density, const Config& config, bool filming);
    static Size windowSize(float u, const Config& config, bool filming, bool compact);

    // Vrai une fois l'animation de repli terminée : la fenêtre peut alors rétrécir.
    bool collapsed(const Config& config) const {
        return config.compact && folded_.value() >= 1;
    }

    // Montre un instant, sur le bouton de l'outil, si l'image ou la vidéo est enregistrée.
    void showCaptured(bool saved) { captured_ = {kNoticeTime, saved}; }
    void showRecorded(bool saved) { recorded_ = {kNoticeTime, saved}; }

    // Renvoie true tant qu'une animation est en cours.
    bool draw(Canvas& canvas, const Metrics& metrics, const UiState& state, float dt, float u);
    void touch(const TouchEvent& event, const Metrics& metrics, const UiState& state,
               Point windowOrigin, float u);

private:
    enum class Button { None, Logo, Run, Capture, Record, Pause, Settings, Hide };

    // Un bouton et sa place, en dp depuis le haut de la fenêtre.
    struct Slot {
        Button button;
        float top;
        float height;
    };

    struct Notice {
        float left = 0;  // Secondes restantes.
        bool good = true;
    };
    static constexpr float kNoticeTime = 1.4f;

    static std::vector<Slot> slots(const Config& config, bool filming);
    static float windowHeight(const Config& config, bool filming);  // En dp, panneau ouvert.
    static Rect area(const Slot& slot, float u);
    static Button hit(Point p, float u, const UiState& state);

    // Le bouton d'un outil ou de la roue crantée ; `shown` : 0 = caché, 1 = visible.
    void drawRun(Canvas& canvas, Point center, bool running, float u, float shown) const;
    void drawRecord(Canvas& canvas, Point center, const RecorderState& recorder, float u,
                    float shown, Color idle);
    static void drawNotice(Canvas& canvas, Point center, const Notice& notice, float u,
                           float shown);

    TextEngine& text_;
    Actions& actions_;

    Eased active_{0, 12};  // 0 = prêt, 1 = en train de cliquer.
    Eased folded_{0, 16};  // 0 = ouvert, 1 = pastille.
    Eased badge_{0, 12};   // 1 = une nouvelle version est annoncée.
    Eased filming_{0, 12};  // 1 = le logo dit qu'on filme : rouge, ou orange en pause.
    Eased paused_{0, 12};
    Notice captured_;
    Notice recorded_;
    bool first_ = true;

    Button pressed_ = Button::None;
    bool touching_ = false;
    bool dragging_ = false;
    Point grabScreen_{};
    Point grabOrigin_{};
};

}  // namespace helix
