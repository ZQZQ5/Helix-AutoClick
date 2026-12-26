#pragma once

#include <cstdint>
#include <optional>

#include "core/config.h"
#include "core/geometry.h"
#include "core/picture.h"
#include "core/screen_text.h"
#include "core/update_flow.h"
#include "gfx/text.h"
#include "i18n/strings.h"

namespace helix {

enum class TouchAction { Down, Move, Up, Cancel };

// Au-delà, un appui devient un glissement. En dp d'écran, quelle que soit l'échelle de la vue.
inline constexpr float kDragSlop = 8;
// Au-delà, un appui est maintenu : il ouvre des réglages.
inline constexpr float kHoldSeconds = 0.45f;

struct TouchEvent {
    TouchAction action;
    Point local;   // Dans la vue.
    Point screen;  // Sur l'écran : stable même quand la fenêtre se déplace sous le doigt.
};

// Taille d'une vue et correspondance dp/sp vers pixels.
struct Metrics {
    Size size;
    float density = 1;
    float fontScale = 1;
};

// L'enregistrement de l'écran, vu par les vues.
struct RecorderState {
    enum class Stage {
        Idle,
        Asking,  // Android demande son accord à l'utilisateur.
        Recording,
        Paused,
        Saving,
    };
    Stage stage = Stage::Idle;
    int seconds = 0;  // Durée de la vidéo jusqu'ici, sans les pauses.

    bool idle() const { return stage == Stage::Idle; }
    // Une vidéo est commencée, en pause ou non.
    bool filming() const { return stage == Stage::Recording || paused(); }
    bool paused() const { return stage == Stage::Paused; }
};

// Les images que cherchent les curseurs.
class Pictures {
public:
    virtual const Picture* find(int id) const = 0;  // Nul si elle a disparu.

protected:
    ~Pictures() = default;
};

// Ce que les vues affichent. Elles ne modifient rien : elles passent par Actions.
struct UiState {
    bool serviceReady = false;
    bool running = false;
    bool animate = true;
    bool canCapture = false;  // Lire l'écran : Android 11 ou plus récent.
    const Config& config;
    const Strings& strings;
    // Jamais nul dans l'appli ; les vues qui n'en parlent pas l'ignorent.
    const UpdateFlow* update = nullptr;
    // Le bord où se trouve vraiment le panneau : il s'écarte des curseurs qu'il couvrirait.
    bool panelOnRight = true;
    // Android 13 et plus : l'accessibilité peut être refusée à une appli installée hors magasin.
    bool mayBlockAccess = false;
    // L'appli affichée ; nul à l'accueil du téléphone, dans Helix, ou si on ne le sait pas.
    const AppInfo* app = nullptr;
    bool canRecord = false;  // Filmer l'écran : Android 10 ou plus récent.
    RecorderState recorder{};
    const Pictures* pictures = nullptr;
};

// Ce que l'utilisateur a entouré sur l'écran figé.
struct ImagePick {
    Rect area;    // En pixels d'écran, entiers.
    Point click;  // Où cliquer, en fraction de cette zone.
};

// Le nom d'un outil, partout le même.
inline Text nameOf(Tool tool) {
    return tool == Tool::Capture    ? Text::Capture
           : tool == Tool::Recorder ? Text::Recorder
                                    : Text::Clicker;
}

// Tout ce qu'une vue peut demander.
class Actions {
public:
    // Mise à jour de l'appli
    virtual void installUpdate() = 0;  // Télécharge, puis laisse Android demander confirmation.
    virtual void dismissUpdate() = 0;  // Ne plus annoncer cette version ; elle reste proposée.
    virtual void showUpdate() = 0;     // Ouvre l'annonce sur l'écran principal.
    virtual void searchUpdate() = 0;   // Cherche tout de suite : voir UpdateFlow::search().

    // Configs
    virtual void addGeneralConfig() = 0;
    virtual void removeConfig(int id) = 0;

    // Panneau et écran principal
    virtual void toggleOverlay() = 0;
    virtual void toggleRunning() = 0;
    virtual void toggleCompact() = 0;
    virtual void openServiceSettings() = 0;
    virtual void openAppInfo() = 0;  // La fiche de Helix, où débloquer l'accès.
    virtual void movePanel(Point topLeft) = 0;
    virtual void dropPanel() = 0;

    // Curseurs
    virtual void addCursor() = 0;
    virtual void removeCursor(int id) = 0;
    virtual void moveCursor(int id, Point center) = 0;  // En pixels d'écran.
    virtual void moveSwipeEnd(int id, Point end) = 0;   // Idem.
    virtual void dropCursor(int id) = 0;
    // Ouvre la pipette sur l'écran figé, à partir de la couleur sous le curseur, pour sa
    // condition de couleur. Sans effet si UiState::canCapture est faux.
    virtual void takeColorUnder(int id) = 0;  // Celle que le curseur recouvre en ce moment.
    virtual void openColorPicker(int id) = 0;
    // Vide : annulé, la couleur ne change pas.
    virtual void closeColorPicker(std::optional<std::uint32_t> rgb) = 0;
    // Un nouveau curseur, qui cliquera sur une image à entourer tout de suite.
    virtual void addImageCursor() = 0;
    virtual void chooseImage(int id) = 0;  // L'image d'un curseur, à entourer sur l'écran figé.
    virtual void closeImagePicker(std::optional<ImagePick> pick) = 0;  // Vide : annulé.
    // De même pour un texte.
    virtual void addTextCursor() = 0;
    virtual void chooseText(int id) = 0;
    virtual void closeTextPicker(std::optional<Piece> pick) = 0;  // Vide : annulé.
    // Cherche tout de suite l'image ou le texte de ce curseur, et dit s'il y est.
    virtual void testWatch(int id) = 0;

    // Capture et vidéo
    virtual void takeScreenshot() = 0;
    virtual void toggleRecording() = 0;
    virtual void togglePause() = 0;  // De la vidéo en cours.

    // Menu
    virtual void openMenu() = 0;
    virtual void openToolMenu(Tool tool) = 0;  // Directement sur la page d'un outil.
    virtual void openCursorMenu(int id) = 0;
    virtual void closeMenu() = 0;
    // `final` : false pendant un glissement, pour n'enregistrer qu'au lever du doigt.
    virtual void applyConfig(const Config& config, bool final) = 0;

protected:
    ~Actions() = default;
};

}  // namespace helix
