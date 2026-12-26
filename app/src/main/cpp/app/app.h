#pragma once

#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "app/click_feedback.h"
#include "app/panel_dock.h"
#include "app/picture_store.h"
#include "app/platform.h"
#include "core/config.h"
#include "core/config_store.h"
#include "core/pauses.h"
#include "engine/click_engine.h"
#include "engine/color_watch.h"
#include "engine/image_watch.h"
#include "engine/text_watch.h"
#include "gfx/text.h"
#include "i18n/strings.h"
#include "ui/banner_view.h"
#include "ui/crop_view.h"
#include "ui/cursor_view.h"
#include "ui/home_view.h"
#include "ui/menu/menu_view.h"
#include "ui/panel_view.h"
#include "ui/picker_view.h"
#include "ui/text_pick_view.h"

namespace helix {

struct WindowSpec {
    SurfaceId surface = kPanelSurface;
    Rect bounds;  // En pixels d'écran.
    bool touchable = true;
    int opacity = 100;  // En pourcent ; 0 = présente mais invisible.
    bool keepsAwake = false;  // Le téléphone ne se met pas en veille tant qu'elle est là.
};

// Relie la configuration, le moteur et les vues. Tout s'exécute sur le thread principal
// d'Android, sauf les méthodes marquées « tout thread ».
class App final : private Actions {
public:
    using Time = std::chrono::steady_clock::time_point;

    // `systemLanguage` : utilisée tant que l'utilisateur n'a pas choisi.
    App(std::unique_ptr<Platform> platform, std::unique_ptr<TextRasterizer> rasterizer,
        std::string configPath, Language systemLanguage);

    void setServiceConnected(bool connected);
    void setScreen(Size size, Insets cutout, float density);
    void setHomeInsets(Insets insets);
    void setAnimated(bool animate);
    void stopClicking();

    // Les fenêtres flottantes à afficher, du dessous vers le dessus.
    std::vector<WindowSpec> windows() const;

    // Renvoie true s'il faut redessiner à la prochaine image.
    bool draw(SurfaceId surface, Canvas& canvas, float density, float fontScale);
    void touch(SurfaceId surface, TouchEvent event);

    void gestureFinished(std::uint64_t id, bool completed);  // Tout thread.
    void directFinished(int cursorId, DirectResult result);  // Tout thread.
    void called();  // Thread principal. Voir Platform::callBack().
    // Un vrai doigt vient de se poser hors des fenêtres de Helix. Tout thread.
    void userTouched() { engine_.onUserTouch(); }
    // `requestedAt` : instant où la capture a été demandée.
    void watchCaptured(const ScreenImage& image, Time requestedAt);  // Tout thread.
    void pickCaptured(const ScreenImage* image);  // Thread principal ; nullptr = échec.
    // Le texte de cette même image, un peu plus tard, s'il a été demandé. nullptr = échec.
    void pickRead(const Words* words);

    // Lecture du texte des captures surveillées. Tout thread. La partie à lire, vide s'il n'y a rien à
    // lire ; puis ce qui y a été lu.
    std::optional<Rect> textArea(Size image) const { return texts_.area(image); }
    void textRead(const Words& words, Size image, Time requestedAt);

    // Capture et vidéo. Thread principal.
    void screenshotTaken();  // L'image est prise : Helix peut réapparaître.
    void screenshotDone(bool saved);
    void recordingStarted();
    enum class RecordingEnd { Saved, Cancelled, Failed };
    void recordingStopped(RecordingEnd end);

    // Une appli s'affiche ; `package` vide à l'accueil du téléphone et dans Helix.
    void appInFront(const AppInfo& app);

    // L'écran principal vient au premier plan.
    void homeOpened();
    // Mise à jour. Thread principal.
    void releaseFound(const Release& release);
    void updateSearchFailed();
    void updateDownloaded(std::int64_t bytes);
    void updateInstalling();
    void updateStopped(bool failed);  // Échec, ou annulée par l'utilisateur.

private:
    // Lecture d'une couleur à l'écran : Helix s'efface, une capture arrive, puis la couleur sous
    // le curseur est prise d'office, ou la pipette s'ouvre.
    // `Testing` : ce qu'attend un curseur est cherché une fois, pour dire s'il est là. Un texte se lit
    // ensuite, dans `TestingText` : la capture est faite, Helix peut réapparaître. De même pour toutes les
    // conditions d'un scénario, avec `TestingScenario`.
    enum class Picking {
        None, Automatic, OpeningPicker, InPicker, OpeningCrop, InCrop, OpeningText, InText, Testing,
        TestingText, TestingScenario, TestingScenarioText
    };

    void installUpdate() override;
    void dismissUpdate() override;
    void showUpdate() override;
    void searchUpdate() override;
    void addGeneralConfig() override;
    void removeConfig(int id) override;
    void toggleOverlay() override;
    void toggleRunning() override;
    void toggleCompact() override;
    void openServiceSettings() override;
    void openAppInfo() override;
    void movePanel(Point topLeft) override;
    void dropPanel() override;
    void addCursor() override;
    void removeCursor(int id) override;
    void moveCursor(int id, Point center) override;
    void moveSwipeEnd(int id, Point end) override;
    void dropCursor(int id) override;
    void takeColorUnder(int id) override;
    void openColorPicker(ConditionRef target) override;
    void closeColorPicker(std::optional<ColorPick> pick) override;
    void takeScreenshot() override;
    void toggleRecording() override;
    void togglePause() override;
    void choosePlace(int scenario) override;
    void chooseImage(ConditionRef target) override;
    void closeImagePicker(std::optional<ImagePick> pick) override;
    void chooseText(ConditionRef target) override;
    void closeTextPicker(std::optional<Piece> pick) override;
    void testWatch(ConditionRef target) override;
    void testScenario(int id) override;
    void openMenu() override;
    void openToolMenu(Tool tool) override;
    void openCursorMenu(int id) override;
    void closeMenu() override;
    void applyConfig(const Config& config, bool final) override;

    UiState state() const;
    bool overlayShown() const { return serviceConnected_ && config_.overlayVisible; }
    bool cursorsShown() const {
        return overlayShown() && config_.tools.clicker && !config_.compact;
    }
    std::vector<Point> cursorPoints() const;  // Arrivées des glissements comprises.
    Point freeSpotInFraction() const;  // Où poser un nouveau curseur sans en couvrir un autre.
    CursorView& cursorView(SurfaceId surface);
    void requestCursorFrames(int id);  // Tout thread.
    bool drawPanel(Canvas& canvas, const Metrics& metrics, float dt);
    float panelUnit() const;

    void showMenu();
    void startPicking(Picking how, ConditionRef target);
    // Ce que règle le choix en cours, créé au besoin : un curseur, ou la condition d'un scénario. Vide
    // s'il n'y a plus de place. `at` : où poser un nouveau curseur, en fraction de l'écran.
    struct Settled {
        ScreenCondition* watch = nullptr;
        Cursor* cursor = nullptr;  // Nul pour la condition d'un scénario.
        bool created = false;
    };
    Settled settle(Point at);
    void finishPicking(const Settled& settled);
    void stopPicking();
    // La capture est en route, et rien de Helix ne doit y paraître.
    bool capturing() const {
        return shooting_ || picking_ == Picking::Automatic || picking_ == Picking::OpeningPicker ||
               picking_ == Picking::OpeningCrop || picking_ == Picking::OpeningText ||
               picking_ == Picking::Testing || picking_ == Picking::TestingScenario;
    }
    // Une vue plein écran montre la capture.
    bool choosing() const {
        return picking_ == Picking::InPicker || picking_ == Picking::InCrop || picking_ == Picking::InText;
    }
    void tellIfFound(const ScreenCondition& watch, const ScreenImage& image);
    void tellWhatIsRead(const ScreenCondition& watch, const Words& words);
    void tellIfPlays();
    // Prend la couleur sous un curseur qui en surveille une sans qu'elle ait été choisie.
    void pickMissingColor();
    // Pendant ce temps, aucun clic ne part : il tomberait sur Helix, ou accepterait à la place de
    // l'utilisateur la demande d'Android de filmer l'écran.
    bool helixInTheWay() const {
        return !fingers_.empty() || menuOpen_ || picking_ != Picking::None || shooting_ ||
               recorder_ == RecorderState::Stage::Asking;
    }
    bool filming() const { return RecorderState{recorder_}.filming(); }
    int filmedSeconds() const;
    void stopRecording();
    // La notif en haut de l'écran.
    void announce(bool good, std::string title, std::string detail);
    bool bannerBlursColor() const;
    void updateHold();
    void trackFinger(SurfaceId surface, const TouchEvent& event);
    bool cancelledByUs(SurfaceId surface, const TouchEvent& event) const;
    std::vector<Point> scenarioSpots() const;
    bool blursColor(Point at, int exceptCursor) const;
    bool pathsShown() const;
    bool pathsBlurColor() const;
    void drawPaths(Canvas& canvas) const;
    void placePanel(bool animate);
    // Les curseurs actifs, sauf ceux que le panneau couvre malgré tout : Helix ne doit jamais
    // cliquer sur lui-même.
    ClickPlan plan() const;
    ScenarioPlans scenarios() const;
    void updatePlan();
    void updateWatch();  // Tout thread.
    void updateTouchPause();
    // Charge la config de l'appli affichée, si ce n'est pas déjà la sienne.
    void followApp();
    void dropSetup();  // Oublie tout ce qui tenait aux curseurs de la config quittée.
    // À appeler après toute modification de config_.
    void configChanged(bool save);
    void refresh();
    void engineStopped();  // Thread du moteur.
    void deedAsked(StepKind kind, int scenario);  // Idem.
    float frameTime(SurfaceId surface);

    std::unique_ptr<Platform> platform_;
    const std::string configPath_;
    Config config_;
    Strings strings_;
    UpdateFlow update_;
    Time lastUpdateCheck_ = Time::min();
    void lookForUpdate();  // Sauf si l'utilisateur l'a coupé, ou si c'est trop récent.
    void updateChanged();

    AppInfo app_;  // Affichée en ce moment ; vide si ce n'est pas une appli à config.
    bool watchingApps_ = false;
    bool serviceConnected_ = false;
    std::atomic<bool> animate_{true};
    bool menuOpen_ = false;
    bool pillWindow_ = false;  // La fenêtre du panneau est réduite à la pastille.
    Picking picking_ = Picking::None;
    ConditionRef pickingFor_{};
    std::vector<ScreenSample> tested_;  // Ce que l'essai d'un scénario a vu.

    bool shooting_ = false;     // Helix s'efface le temps d'une capture.
    bool savingShot_ = false;   // L'image n'est pas encore dans la galerie.
    RecorderState::Stage recorder_ = RecorderState::Stage::Idle;
    Time recordingSince_{};
    Pauses pauses_;
    int filmed_ = 0;  // Durée de la dernière vidéo, en secondes.
    bool updateAfterRecording_ = false;  // Installer tuerait l'appli, et la vidéo avec.

    // Les doigts posés sur Helix, un par fenêtre : plusieurs peuvent l'être à la fois.
    struct Finger {
        Time since;
        Point from;
    };
    std::map<SurfaceId, Finger> fingers_;

    Size screen_{};
    Insets cutout_{};
    float density_ = 1;

    TextEngine text_;
    HomeView home_;
    PanelView panel_;
    PanelDock dock_;
    BannerView banner_;
    MenuView menu_;
    PickerView picker_;
    CropView crop_;
    TextPickView textPick_;
    PictureStore pictures_;
    std::map<SurfaceId, CursorView> cursors_;
    std::map<SurfaceId, Metrics> metrics_;
    std::map<SurfaceId, Time> lastFrame_;

    ClickFeedback feedback_;
    ColorWatch colors_;
    ImageWatch images_;
    TextWatch texts_;
    std::atomic<bool> wantsScreen_{false};
    std::atomic<bool> wantsNodes_{false};
    // Les captures demandées avant cet instant montrent peut-être encore Helix.
    std::atomic<Time> colorsValidFrom_{Time::max()};
    struct Deed {
        StepKind kind;
        int scenario;
    };
    std::mutex deedsMutex_;
    std::vector<Deed> deeds_;  // Demandées par les scénarios, à faire sur le thread principal.
    ClickEngine engine_;  // Dernier membre : son thread s'arrête avant que le reste disparaisse.
};

}  // namespace helix
