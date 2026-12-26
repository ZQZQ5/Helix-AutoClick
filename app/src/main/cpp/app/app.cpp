#include "app/app.h"

#include <utility>

#include "app/placement.h"
#include "ui/theme.h"
#include "ui/trajectory.h"

namespace helix {
namespace {

// Écart entre deux curseurs posés automatiquement : ils restent faciles à attraper.
constexpr float kCursorSpacing = 64;  // dp
// Le temps qu'une de nos fenêtres ait vraiment quitté l'écran : son fondu dure 500 ms.
constexpr auto kWindowsSettle = std::chrono::milliseconds{600};
// Un clic injecté n'annule un toucher qu'à son tout début : ensuite, le moteur est suspendu.
constexpr auto kOurCancelDelay = std::chrono::milliseconds{200};
// GitHub limite les demandes anonymes à soixante par heure ; dix appuis de suite n'en valent qu'une.
constexpr auto kUpdateCheckEvery = std::chrono::minutes{10};
constexpr auto kUpdateRetryAfter = std::chrono::minutes{1};  // Après un échec : le réseau revient.
constexpr float kStillFinger = 8;     // dp
constexpr float kPathReach = 8;       // dp : une trajectoire, et la zone où l'écran est lu.
constexpr float kMarkReach = 26;      // dp : anneau, onde et numéro d'un curseur de taille moyenne.

Config defaultsFor(Language language) {
    Config config;
    config.language = language;
    return config;
}

std::int64_t microseconds(std::chrono::steady_clock::time_point at) {
    return std::chrono::duration_cast<std::chrono::microseconds>(at.time_since_epoch()).count();
}

SurfaceId surfaceOf(int cursorId) { return kFirstCursorSurface + cursorId; }
SurfaceId swipeSurfaceOf(int cursorId) { return kFirstSwipeSurface + cursorId; }
bool isSwipeEnd(SurfaceId surface) { return surface >= kFirstSwipeSurface; }
int cursorOf(SurfaceId surface) {
    return surface - (isSwipeEnd(surface) ? kFirstSwipeSurface : kFirstCursorSurface);
}

}  // namespace

App::App(std::unique_ptr<Platform> platform, std::unique_ptr<TextRasterizer> rasterizer,
         std::string configPath, Language systemLanguage)
    : platform_(std::move(platform)),
      configPath_(std::move(configPath)),
      config_(loadConfig(configPath_, defaultsFor(systemLanguage))),
      strings_(config_.language),
      update_(platform_->appVersion()),
      text_(std::move(rasterizer)),
      home_(text_, *this),
      panel_(text_, *this),
      banner_(text_),
      menu_(text_, *this),
      picker_(text_, *this,
              [](const Layer& image, Point at) {
                  return colorAt({image.row(0), image.width(), image.height(),
                                  static_cast<std::size_t>(image.width()) * 4},
                                 at);
              }),
      crop_(text_, *this),
      textPick_(text_, *this),
      pictures_(configPath_),
      engine_(
          [this](const Gesture& gesture) {
              feedback_.sent(gesture);
              return platform_->dispatchGesture(gesture);
          },
          [this](const DirectClick& click) { platform_->directClick(click); },
          [this] { engineStopped(); }, platform_->maxStrokes()) {
    updateTouchPause();
    pictures_.clean(config_);
}

// --- Événements venant d'Android ---------------------------------------------------------

void App::setServiceConnected(bool connected) {
    serviceConnected_ = connected;
    if (!connected) {
        engine_.stop();
        menuOpen_ = false;
        fingers_.clear();
        stopPicking();
        shooting_ = savingShot_ = false;
        banner_.hide();
        stopRecording();  // Le bouton pour l'arrêter disparaît avec le panneau.
        updateHold();
        updateWatch();
    }
    watchingApps_ = false;  // Android repart de zéro avec chaque service.
    app_ = {};
    followApp();
    if (watchingApps_) platform_->askAppInFront();
    refresh();
}

void App::setScreen(Size size, Insets cutout, float density) {
    // Android rappelle aussi pour un simple changement de fréquence d'affichage : replacer le
    // panneau à ce moment-là l'arracherait du doigt.
    if (size == screen_ && cutout == cutout_ && density == density_) return;
    screen_ = size;
    cutout_ = cutout;
    density_ = density;
    dock_.setScreen(size, cutout);
    stopPicking();  // L'image figée ne correspond plus à l'écran.
    // Une courte pause : les fenêtres rejoignent leur nouvelle place après nous.
    engine_.setHeld(true);
    placePanel(false);
    updateHold();
    refresh();
}

void App::setHomeInsets(Insets insets) {
    home_.setInsets(insets);
    platform_->requestFrame(kHomeSurface);
}

void App::setAnimated(bool animate) {
    animate_ = animate;
    refresh();
}

void App::stopClicking() {
    if (!engine_.running()) return;
    engine_.stop();
    updateWatch();
    refresh();
}

void App::gestureFinished(std::uint64_t id, bool completed) {
    // Avant le moteur, qui peut envoyer aussitôt le geste suivant.
    const std::vector<int> clicked = feedback_.finished(id, completed);
    engine_.onGestureFinished(id, completed);
    if (!animate_) return;
    for (const int cursor : clicked) platform_->requestFrame(surfaceOf(cursor));
}

void App::directFinished(int cursorId, DirectResult result) {
    if (result == DirectResult::Clicked && feedback_.clicked(cursorId) && animate_) {
        platform_->requestFrame(surfaceOf(cursorId));
    }
    engine_.onDirectFinished(cursorId, result);
}

void App::watchCaptured(const ScreenImage& image, Time requestedAt) {
    if (requestedAt < colorsValidFrom_.load()) return;
    std::vector<ScreenSample> samples = colors_.sample(image);
    const std::vector<ScreenSample> images = images_.sample(image);
    samples.insert(samples.end(), images.begin(), images.end());
    engine_.setSamples(samples, requestedAt);
}

void App::textRead(const Words& words, Size image, Time requestedAt) {
    if (requestedAt < colorsValidFrom_.load()) return;
    engine_.setSamples(texts_.sample(words, image), requestedAt);
}

void App::pickCaptured(const ScreenImage* image) {
    if (!capturing() || shooting_) return;
    Cursor* cursor = config_.find(pickingFor_);
    // Une image d'une autre taille date d'avant une rotation : elle montrerait un autre endroit.
    const bool usable = image != nullptr && static_cast<float>(image->width) == screen_.w &&
                        static_cast<float>(image->height) == screen_.h;
    if (usable && picking_ == Picking::OpeningCrop) {  // Peut-être pour un curseur encore à créer.
        Layer frozen;
        frozen.assign(image->pixels, image->width, image->height, image->stride);
        crop_.open(std::move(frozen));
        picking_ = Picking::InCrop;
        refresh();
        return;
    }
    if (usable && picking_ == Picking::OpeningText) {
        Layer frozen;
        frozen.assign(image->pixels, image->width, image->height, image->stride);
        textPick_.open(std::move(frozen));
        picking_ = Picking::InText;
        refresh();
        return;
    }
    if (!usable || cursor == nullptr) {
        stopPicking();
        configChanged(true);
        return;
    }
    const Point at = onScreen(*cursor, screen_);
    if (picking_ == Picking::OpeningPicker) {
        Layer frozen;
        frozen.assign(image->pixels, image->width, image->height, image->stride);
        picker_.open(std::move(frozen), at);
        picking_ = Picking::InPicker;
        refresh();
        return;
    }
    if (picking_ == Picking::Testing && cursor->watch.target == Target::Text) {
        picking_ = Picking::TestingText;
        refresh();
        return;
    }
    if (picking_ == Picking::Testing) {
        tellIfFound(*cursor, *image);
        stopPicking();
        refresh();
        return;
    }
    cursor->watch.choose(colorAt(*image, at));
    stopPicking();
    configChanged(true);
}

// --- Capture et vidéo -------------------------------------------------------------------------

void App::takeScreenshot() {
    if (!platform_->canCaptureScreen() || savingShot_ || picking_ != Picking::None) return;
    shooting_ = savingShot_ = true;
    platform_->hapticTick();
    refresh();
    platform_->takeScreenshot(config_.captureQuality);
}

void App::screenshotTaken() {
    shooting_ = false;
    refresh();
}

void App::screenshotDone(bool saved) {
    if (!savingShot_) return;
    shooting_ = savingShot_ = false;
    panel_.showCaptured(saved);
    announce(saved, strings_(saved ? Text::CaptureSaved : Text::CaptureFailed),
             strings_(saved ? Text::InAlbum : Text::NotSaved));
    platform_->hapticTick();
    refresh();
}

void App::toggleRecording() {
    using Stage = RecorderState::Stage;
    if (filming()) {
        stopRecording();
        platform_->hapticTick();
        return;
    }
    if (recorder_ != Stage::Idle || !platform_->canRecordScreen()) return;
    // L'installation fermerait Helix en pleine vidéo.
    const UpdateFlow::Stage update = update_.stage();
    if (update == UpdateFlow::Stage::Downloading || update == UpdateFlow::Stage::Installing) return;
    recorder_ = Stage::Asking;
    platform_->hapticTick();
    refresh();
    platform_->startRecording(config_.recording);
}

void App::togglePause() {
    if (!filming()) return;
    const bool pause = recorder_ == RecorderState::Stage::Recording;
    const std::int64_t now = microseconds(std::chrono::steady_clock::now());
    if (pause) {
        pauses_.begin(now);
    } else {
        pauses_.end(now);
    }
    recorder_ = pause ? RecorderState::Stage::Paused : RecorderState::Stage::Recording;
    platform_->pauseRecording(pause);
    platform_->hapticTick();
    refresh();
}

int App::filmedSeconds() const {
    const std::int64_t now = microseconds(std::chrono::steady_clock::now());
    return static_cast<int>((now - microseconds(recordingSince_) - pauses_.before(now)) / 1'000'000);
}

void App::stopRecording() {
    if (!filming()) return;
    filmed_ = filmedSeconds();
    recorder_ = RecorderState::Stage::Saving;
    platform_->stopRecording();
    placePanel(false);  // Le bouton de pause s'en va.
    refresh();
}

void App::announce(bool good, std::string title, std::string detail) {
    if (!serviceConnected_) return;  // Personne pour l'afficher.
    banner_.show({good, std::move(title), std::move(detail)});
}

// Vrai si la notif cacherait l'écran là où un curseur en marche le lit.
bool App::bannerBlursColor() const {
    const Rect banner = BannerView::bounds(screen_, cutout_, density_);
    return engine_.running() &&
           std::any_of(config_.cursors.begin(), config_.cursors.end(), [&](const Cursor& cursor) {
               return cursor.enabled && cursor.watch.active() &&
                      banner.contains(onScreen(cursor, screen_));
           });
}

void App::recordingStarted() {
    recorder_ = RecorderState::Stage::Recording;
    recordingSince_ = std::chrono::steady_clock::now();
    pauses_ = {};
    placePanel(false);  // Un bouton de plus : la pause.
    // Panneau masqué pendant qu'Android demandait son accord : plus rien ne pourrait l'arrêter.
    if (!overlayShown() || updateAfterRecording_) stopRecording();
    refresh();
}

void App::recordingStopped(RecordingEnd end) {
    if (filming()) filmed_ = filmedSeconds();  // Android l'a arrêtée de lui-même.
    recorder_ = RecorderState::Stage::Idle;
    placePanel(false);
    if (end != RecordingEnd::Cancelled) {
        const bool saved = end == RecordingEnd::Saved;
        panel_.showRecorded(saved);
        announce(saved, strings_(saved ? Text::VideoSaved : Text::VideoFailed),
                 saved ? strings_(Text::VideoInAlbum, clockTime(filmed_))
                       : std::string(strings_(Text::NotSaved)));
        platform_->hapticTick();
    }
    refresh();
    if (std::exchange(updateAfterRecording_, false)) installUpdate();
}

// --- Configs -----------------------------------------------------------------------------------

void App::appInFront(const AppInfo& app) {
    if (app == app_) return;
    app_ = app;
    const int before = config_.activeProfile;
    followApp();
    if (config_.activeProfile == before) {
        platform_->requestFrame(kMenuSurface);
        return;
    }
    if (menuOpen_) menu_.open();  // La page ouverte parlait peut-être d'un curseur de l'autre.
    configChanged(true);
}

void App::followApp() {
    // À la première config d'appli, puis plus jamais s'il n'en reste aucune : Helix n'a pas à
    // savoir ce qui s'affiche quand il n'en fait rien.
    if (const bool watch = serviceConnected_ && config_.hasAppProfiles(); watch != watchingApps_) {
        watchingApps_ = watch;
        platform_->watchApps(watch);
    }
    const int wanted = config_.profileFor(app_.package);
    if (wanted == config_.activeProfile) return;
    config_.activate(wanted);
    dropSetup();
}

void App::dropSetup() {
    // Des clics pensés pour une appli n'ont rien à faire dans une autre.
    engine_.stop();
    stopPicking();
    cursors_.clear();
}

void App::addGeneralConfig() {
    const int before = config_.activeProfile;
    if (!config_.addGeneral()) return;
    if (config_.activeProfile != before) dropSetup();
    platform_->hapticTick();
    configChanged(true);
}

void App::removeConfig(int id) {
    const int before = config_.activeProfile;
    if (!config_.removeProfile(id)) return;
    if (config_.activeProfile != before) dropSetup();
    followApp();
    platform_->hapticTick();
    configChanged(true);
}

// --- Mise à jour ------------------------------------------------------------------------------

void App::homeOpened() { lookForUpdate(); }

void App::lookForUpdate() {
    const Time now = std::chrono::steady_clock::now();
    const bool recent = lastUpdateCheck_ != Time::min() && now - lastUpdateCheck_ < kUpdateCheckEvery;
    if (!config_.checkUpdates || recent) return;
    lastUpdateCheck_ = now;
    platform_->checkForUpdate();
}

// Demandée par l'utilisateur : ni l'attente entre deux recherches, ni le réglage qui coupe les
// automatiques ne s'y opposent.
void App::searchUpdate() {
    if (!update_.beginSearch()) return;
    lastUpdateCheck_ = std::chrono::steady_clock::now();
    platform_->hapticTick();
    platform_->checkForUpdate();
    updateChanged();
}

void App::updateSearchFailed() {
    lastUpdateCheck_ = std::chrono::steady_clock::now() - kUpdateCheckEvery + kUpdateRetryAfter;
    update_.searchFailed();
    updateChanged();
}

void App::updateChanged() {
    platform_->requestFrame(kHomeSurface);
    platform_->requestFrame(kPanelSurface);
    platform_->requestFrame(kMenuSurface);
}

void App::releaseFound(const Release& release) {
    update_.found(release);
    updateChanged();
}

void App::installUpdate() {
    if (recorder_ != RecorderState::Stage::Idle) {
        updateAfterRecording_ = true;
        stopRecording();
        return;
    }
    if (!update_.start()) return;
    platform_->hapticTick();
    platform_->installUpdate(*update_.release());
    updateChanged();
}

void App::dismissUpdate() {
    if (!update_.release()) return;
    config_.dismissedUpdate = update_.release()->version;
    saveConfig(config_, configPath_);
    updateChanged();
}

void App::showUpdate() {
    // Helix passe devant : les clics tomberaient sur son propre écran.
    stopClicking();
    closeMenu();
    config_.dismissedUpdate = {};
    saveConfig(config_, configPath_);
    platform_->openHome();
    updateChanged();
}

void App::updateDownloaded(std::int64_t bytes) {
    update_.downloaded(bytes);
    updateChanged();
}

void App::updateInstalling() {
    update_.installing();
    updateChanged();
}

void App::updateStopped(bool failed) {
    update_.stopped(failed);
    updateChanged();
}

// --- Fenêtres ---------------------------------------------------------------------------------

std::vector<WindowSpec> App::windows() const {
    std::vector<WindowSpec> all;
    if (!serviceConnected_ || screen_.w <= 0) return all;
    if (cursorsShown()) {
        // Une image ou un texte peut être n'importe où : aucun curseur ne doit le couvrir pendant qu'on
        // le cherche.
        const bool seeking = images_.active() || texts_.active();
        if (pathsShown()) {
            const int opacity = engine_.running() && (seeking || pathsBlurColor()) ? 0 : 100;
            all.push_back({kPathSurface, {0, 0, screen_.w, screen_.h}, false, opacity});
        }
        const Size size = CursorView::windowSize(density_, config_.cursorSize);
        const auto add = [&](SurfaceId surface, Point at, int cursor) {
            WindowSpec window;
            window.surface = surface;
            window.bounds = {std::floor(at.x) - std::floor(size.w / 2),
                             std::floor(at.y) - std::floor(size.h / 2), size.w, size.h};
            // En marche, les clics doivent traverser les curseurs pour atteindre l'appli dessous.
            window.touchable = !engine_.running();
            if (engine_.running() && (seeking || blursColor(at, cursor))) window.opacity = 0;
            all.push_back(window);
        };
        for (const Cursor& cursor : config_.cursors) {
            add(surfaceOf(cursor.id), onScreen(cursor, screen_), cursor.id);
            // Au-dessus du départ : posée dessus, l'arrivée doit pouvoir s'en écarter.
            if (cursor.swipes()) add(swipeSurfaceOf(cursor.id), swipeEnd(cursor, screen_), 0);
        }
    }
    if (overlayShown()) {
        all.push_back({kPanelSurface, dock_.bounds(), true, config_.panelOpacity,
                       config_.keepAwake});
    }
    if (menuOpen_) all.push_back({kMenuSurface, {0, 0, screen_.w, screen_.h}, true, 100});
    if (banner_.visible()) {
        all.push_back({kBannerSurface, BannerView::bounds(screen_, cutout_, density_), false,
                       bannerBlursColor() ? 0 : 100});
    }
    // Le temps de lire l'écran, rien de Helix ne doit le cacher.
    if (capturing()) {
        for (WindowSpec& window : all) window.opacity = 0;
    }
    // Android demande s'il peut filmer l'écran : Helix ne doit cacher ni la question, ni ses boutons.
    if (recorder_ == RecorderState::Stage::Asking) {
        for (WindowSpec& window : all) {
            window.opacity = 0;
            window.touchable = false;
        }
    }
    if (choosing()) {
        all.push_back({kPickerSurface, {0, 0, screen_.w, screen_.h}, true, 100});
    }
    return all;
}

bool App::draw(SurfaceId surface, Canvas& canvas, float density, float fontScale) {
    const float dt = frameTime(surface);
    Metrics& metrics = metrics_[surface];
    metrics = {{static_cast<float>(canvas.width()), static_cast<float>(canvas.height())},
               density, fontScale};
    switch (surface) {
        case kHomeSurface: return home_.draw(canvas, metrics, state(), dt);
        case kPanelSurface: return drawPanel(canvas, metrics, dt);
        case kPathSurface: drawPaths(canvas); return false;
        case kBannerSurface: {
            const bool more = banner_.draw(canvas, metrics, animate_, dt);
            if (!banner_.visible()) platform_->syncWindows();  // Sa fenêtre peut partir.
            return more;
        }
        case kMenuSurface: return menu_.draw(canvas, metrics, state(), dt);
        case kPickerSurface:
            if (picking_ == Picking::InText) {
                textPick_.draw(canvas, metrics, state());
            } else if (picking_ == Picking::InCrop) {
                crop_.draw(canvas, metrics, state());
            } else {
                picker_.draw(canvas, metrics, state());
            }
            return false;
        default: break;
    }
    const int id = cursorOf(surface);
    const Cursor* cursor = config_.find(id);
    if (cursor == nullptr) return false;  // Supprimé, sa fenêtre va disparaître.
    CursorView& view = cursorView(surface);
    if (isSwipeEnd(surface)) {
        view.pointTo(swipeEnd(*cursor, screen_) - onScreen(*cursor, screen_));
    } else if (feedback_.take(id)) {
        view.pulse();
    }
    return view.draw(canvas, metrics, state(), dt);
}

bool App::drawPanel(Canvas& canvas, const Metrics& metrics, float dt) {
    const bool sliding = dock_.sliding();
    if (sliding) {
        dock_.step(dt);
        platform_->syncWindows();
    }
    const bool more = panel_.draw(canvas, metrics, state(), dt, panelUnit());
    if (panel_.collapsed(config_) != pillWindow_) {
        pillWindow_ = !pillWindow_;
        placePanel(false);
    }
    return more || sliding;
}

void App::touch(SurfaceId surface, TouchEvent event) {
    // Un curseur posé sur l'écran principal : c'est notre propre clic qui arrive. Le suivre
    // rouvrirait par exemple le menu sans fin, par-dessus « Arrêter ».
    const std::vector<Point> points = cursorPoints();
    if (surface == kHomeSurface && engine_.running() &&
        std::any_of(points.begin(), points.end(),
                    [&](Point p) { return length(event.screen - p) < 2; })) {
        return;
    }
    if (cancelledByUs(surface, event)) event.action = TouchAction::Up;
    // Avant toute sortie : un doigt levé d'une fenêtre qui disparaît doit être oublié aussi.
    trackFinger(surface, event);
    const auto known = metrics_.find(surface);
    if (known == metrics_.end()) return;  // Pas encore dessinée, ou curseur supprimé.
    const Metrics metrics = known->second;

    switch (surface) {
        case kHomeSurface: home_.touch(event, metrics, state()); break;
        case kMenuSurface: menu_.touch(event, metrics, state()); break;
        case kPickerSurface:
            if (picking_ == Picking::InText) {
                textPick_.touch(event, metrics);
            } else if (picking_ == Picking::InCrop) {
                crop_.touch(event, metrics);
            } else {
                picker_.touch(event, metrics);
            }
            break;
        case kPanelSurface: {
            // Le panneau sert des jours sans que l'écran principal soit rouvert.
            if (event.action == TouchAction::Down) lookForUpdate();
            const Rect bounds = dock_.bounds();
            panel_.touch(event, metrics, state(), {bounds.x, bounds.y}, panelUnit());
            break;
        }
        default: {
            const Cursor* cursor = config_.find(cursorOf(surface));
            if (cursor == nullptr) return;
            cursorView(surface).touch(event, metrics,
                                      isSwipeEnd(surface) ? swipeEnd(*cursor, screen_)
                                                          : onScreen(*cursor, screen_));
            break;
        }
    }
    platform_->requestFrame(surface);
}

// --- Panneau et écran principal ---------------------------------------------------------------

void App::toggleOverlay() {
    config_.overlayVisible = !config_.overlayVisible;
    // Masquer coupe tout : rien ne tourne sans panneau visible pour l'arrêter.
    if (!config_.overlayVisible) {
        engine_.stop();
        stopRecording();
        closeMenu();
    }
    platform_->hapticTick();
    configChanged(true);
}

void App::toggleRunning() {
    if (engine_.running()) {
        engine_.stop();
    } else if (overlayShown() && config_.tools.clicker) {
        placePanel(false);
        engine_.start(plan());
    }
    updateWatch();
    platform_->hapticTick();
    refresh();
}

void App::toggleCompact() {
    config_.compact = !config_.compact;
    // En s'ouvrant la fenêtre reprend sa taille avant l'animation ; en se repliant, après.
    if (!config_.compact) pillWindow_ = false;
    platform_->hapticTick();
    configChanged(true);
}

void App::openServiceSettings() { platform_->openServiceSettings(); }

void App::openAppInfo() { platform_->openAppInfo(); }

void App::movePanel(Point topLeft) {
    dock_.drag(topLeft);
    platform_->syncWindows();
}

void App::dropPanel() {
    dock_.drop(config_);
    placePanel(!engine_.running());
    saveConfig(config_, configPath_);
}

// --- Curseurs ---------------------------------------------------------------------------------

Point App::freeSpotInFraction() const {
    const Point spot = freeSpot(screen_, kCursorSpacing * density_, cursorPoints(), dock_.bounds());
    return {spot.x / screen_.w, spot.y / screen_.h};
}

void App::addCursor() {
    if (screen_.w <= 0) return;
    if (config_.addCursor(freeSpotInFraction()) == nullptr) return;
    platform_->hapticTick();
    configChanged(true);
}

void App::removeCursor(int id) {
    if (!config_.removeCursor(id)) return;
    for (const SurfaceId surface : {surfaceOf(id), swipeSurfaceOf(id)}) {
        cursors_.erase(surface);
        metrics_.erase(surface);
        lastFrame_.erase(surface);
        fingers_.erase(surface);
    }
    platform_->hapticTick();
    configChanged(true);
}

void App::moveCursor(int id, Point center) {
    Cursor* cursor = config_.find(id);
    if (cursor == nullptr || screen_.w <= 0) return;
    cursor->moveStart({center.x / screen_.w, center.y / screen_.h});
    platform_->syncWindows();
    requestCursorFrames(id);
}

void App::moveSwipeEnd(int id, Point end) {
    Cursor* cursor = config_.find(id);
    if (cursor == nullptr || screen_.w <= 0) return;
    cursor->moveSwipeEnd({end.x / screen_.w, end.y / screen_.h});
    platform_->syncWindows();
    requestCursorFrames(id);
}

void App::dropCursor(int) {
    placePanel(true);
    saveConfig(config_, configPath_);
}

// --- Couleur à l'écran -------------------------------------------------------------------------

void App::takeColorUnder(int id) {
    platform_->hapticTick();
    startPicking(Picking::Automatic, id);
}

void App::openColorPicker(int id) { startPicking(Picking::OpeningPicker, id); }

void App::closeColorPicker(std::optional<std::uint32_t> rgb) {
    if (Cursor* cursor = config_.find(pickingFor_); cursor != nullptr && rgb) {
        cursor->watch.choose(*rgb);
        platform_->hapticTick();
    }
    stopPicking();
    configChanged(rgb.has_value());
}

// --- Image à l'écran ---------------------------------------------------------------------------

void App::addImageCursor() {
    // Le curseur ne naît qu'à la validation. L'ajouter ici reposerait le panneau et le menu par-dessus
    // lui, et l'ancien menu pourrait se retrouver sur la capture.
    platform_->hapticTick();
    startPicking(Picking::OpeningCrop, kNewCursor);
}

void App::chooseImage(int id) {
    platform_->hapticTick();
    startPicking(Picking::OpeningCrop, id);
}

void App::closeImagePicker(std::optional<ImagePick> pick) {
    const bool create = pickingFor_ == kNewCursor;
    std::optional<int> image;
    if (pick) image = pictures_.add(crop_.image().cut(pick->area), config_);
    Cursor* cursor = nullptr;
    if (image) cursor = create ? config_.addCursor({}) : config_.find(pickingFor_);
    if (cursor != nullptr) {
        ScreenCondition& watch = cursor->watch;
        if (!watch.active()) watch.rule = ScreenRule::Is;
        watch.target = Target::Image;
        watch.image = *image;
        watch.clickAt = pick->click;
        // Le curseur se pose là où il cliquera : on voit tout de suite à quoi il sert.
        const Point at{pick->area.x + pick->click.x * pick->area.w,
                       pick->area.y + pick->click.y * pick->area.h};
        cursor->moveStart({at.x / screen_.w, at.y / screen_.h});
        platform_->hapticTick();
        if (create) menu_.openCursor(cursor->id);  // Pour la tester ou l'ajuster.
    }
    stopPicking();
    if (pick && !image) announce(false, strings_(Text::CaptureFailed), strings_(Text::NotSaved));
    configChanged(true);
}

// --- Texte à l'écran ---------------------------------------------------------------------------

void App::addTextCursor() {
    platform_->hapticTick();
    startPicking(Picking::OpeningText, kNewCursor);
}

void App::chooseText(int id) {
    platform_->hapticTick();
    startPicking(Picking::OpeningText, id);
}

void App::closeTextPicker(std::optional<Piece> pick) {
    const bool create = pickingFor_ == kNewCursor;
    Cursor* cursor = nullptr;
    if (pick) cursor = create ? config_.addCursor(freeSpotInFraction()) : config_.find(pickingFor_);
    if (cursor != nullptr) {
        ScreenCondition& watch = cursor->watch;
        if (!watch.active()) watch.rule = ScreenRule::Is;
        watch.target = Target::Text;
        watch.text = pick->text;
        watch.zone = {pick->box.x / screen_.w, pick->box.y / screen_.h, pick->box.w / screen_.w,
                      pick->box.h / screen_.h};
        // Un compteur va changer : le chercher tel quel ne servirait à rien.
        const std::vector<Number> numbers = numbersIn(pick->text);
        watch.readsNumber = !numbers.empty() && (isCounter(pick->text) || watch.readsNumber);
        if (watch.readsNumber) {
            watch.limit = static_cast<std::int64_t>(
                std::clamp(numbers[0].value, 0.0, static_cast<double>(kMaxNumber)));
        } else {
            const Point at = pick->box.center();
            cursor->moveStart({at.x / screen_.w, at.y / screen_.h});
        }
        platform_->hapticTick();
        if (create) menu_.openCursor(cursor->id);  // Pour le tester ou l'ajuster.
    }
    stopPicking();
    configChanged(true);
}

void App::pickRead(const Words* words) {
    if (picking_ == Picking::InText) {
        textPick_.show(words ? *words : Words{}, {screen_, density_, 1});
        refresh();
    } else if (picking_ == Picking::TestingText) {
        if (const Cursor* cursor = config_.find(pickingFor_)) {
            tellWhatIsRead(*cursor, words ? *words : Words{});
        }
        stopPicking();
        refresh();
    }
}

void App::tellWhatIsRead(const Cursor& cursor, const Words& words) {
    const ScreenCondition& watch = cursor.watch;
    if (!watch.readsNumber) {
        const bool found = findText(words, watch.text).has_value();
        announce(found, strings_(found ? Text::TextFound : Text::TextMissing),
                 strings_(Text::Quoted, watch.text));
    } else {
        const Rect zone{watch.zone.x * screen_.w, watch.zone.y * screen_.h, watch.zone.w * screen_.w,
                        watch.zone.h * screen_.h};
        const std::optional<double> number = numberAt(words, zone);
        if (number) {
            ScreenSample seen;
            seen.number = number;
            const bool clicks = fits(watch, seen);
            announce(clicks, strings_(Text::NumberRead, strings_.count(std::llround(*number))),
                     strings_(clicks ? Text::WouldClick : Text::WouldNotClick));
        } else {
            announce(false, strings_(Text::NumberMissing), strings_(Text::NumberMissingHint));
        }
    }
    platform_->hapticTick();
}

// --- Essai -------------------------------------------------------------------------------------

void App::testWatch(int id) {
    platform_->hapticTick();
    startPicking(Picking::Testing, id);
}

void App::tellIfFound(const Cursor& cursor, const ScreenImage& image) {
    const Picture* wanted = pictures_.find(cursor.watch.image);
    std::optional<Match> match;
    if (wanted != nullptr) {
        match = findPicture(Pyramid(image.pixels, image.width, image.height, image.stride),
                            Pattern(*wanted));
    }
    const int likeness = match ? static_cast<int>(match->score * 100) : 0;
    const bool found = match && likeness >= cursor.watch.likeness;
    announce(found, strings_(found ? Text::ImageFound : Text::ImageMissing),
             strings_(found ? Text::ImageLikeness : Text::ImageBest, strings_.percent(likeness)));
    platform_->hapticTick();
}

void App::startPicking(Picking how, int id) {
    if (picking_ != Picking::None || shooting_ || !platform_->canCaptureScreen()) return;
    const Cursor* cursor = config_.find(id);
    if (screen_.w <= 0 || (id != kNewCursor && cursor == nullptr)) return;
    picking_ = how;
    pickingFor_ = id;
    refresh();
    platform_->captureForPick(how == Picking::OpeningText ||
                              (how == Picking::Testing && cursor->watch.target == Target::Text));
}

void App::stopPicking() {
    picking_ = Picking::None;
    pickingFor_ = 0;
    picker_.close();
    crop_.close();
    textPick_.close();
}

void App::pickMissingColor() {
    for (const Cursor& cursor : config_.cursors) {
        if (!cursor.watch.active() || cursor.watch.target != Target::Color || cursor.watch.chosen) {
            continue;
        }
        startPicking(Picking::Automatic, cursor.id);
        return;
    }
}

// --- Menu ---------------------------------------------------------------------------------------

void App::openMenu() {
    update_.forgetSearch();
    platform_->askAppInFront();  // Pour proposer sa config à l'appli affichée.
    menu_.open();
    showMenu();
}

void App::openToolMenu(Tool tool) {
    platform_->askAppInFront();
    menu_.openTool(tool);
    showMenu();
}

void App::openCursorMenu(int id) {
    menu_.openCursor(id);
    showMenu();
    pickMissingColor();
}

void App::showMenu() {
    menuOpen_ = true;
    // Les clics tomberaient sur le menu : ils reprennent à sa fermeture.
    updateHold();
    platform_->hapticTick();
    refresh();
}

void App::closeMenu() {
    if (!menuOpen_) return;
    menuOpen_ = false;
    updateHold();
    refresh();
}

void App::applyConfig(const Config& config, bool final) {
    config_ = config;
    strings_ = Strings(config_.language);
    // Outil retiré : son bouton n'est plus là pour l'arrêter.
    if (!config_.tools.clicker) engine_.stop();
    if (!config_.tools.recorder) stopRecording();
    if (final) platform_->hapticTick();
    followApp();
    configChanged(final);
    if (final) pickMissingColor();
}

// --- Cohérence ------------------------------------------------------------------------------------

UiState App::state() const {
    RecorderState recorder{recorder_};
    if (recorder.filming()) recorder.seconds = filmedSeconds();
    return {serviceConnected_, engine_.running(), animate_,        platform_->canCaptureScreen(),
            config_,           strings_,          &update_,
            dock_.onRight(),   platform_->mayBlockAccess(),
            app_.package.empty() ? nullptr : &app_,
            platform_->canRecordScreen(),         recorder,         &pictures_};
}

std::vector<Point> App::cursorPoints() const {
    std::vector<Point> points;
    points.reserve(config_.cursors.size());
    for (const Cursor& cursor : config_.cursors) {
        points.push_back(onScreen(cursor, screen_));
        if (cursor.swipes()) points.push_back(swipeEnd(cursor, screen_));
    }
    return points;
}

CursorView& App::cursorView(SurfaceId surface) {
    Actions& actions = *this;  // Héritage privé : la conversion doit se faire ici.
    const auto part = isSwipeEnd(surface) ? CursorView::Part::SwipeEnd : CursorView::Part::Start;
    return cursors_.try_emplace(surface, cursorOf(surface), part, text_, actions).first->second;
}

void App::requestCursorFrames(int id) {
    platform_->requestFrame(surfaceOf(id));
    // Sans effet s'il ne glisse pas.
    platform_->requestFrame(swipeSurfaceOf(id));
    platform_->requestFrame(kPathSurface);
}

float App::panelUnit() const { return PanelView::unit(screen_, density_, config_, filming()); }

void App::updateHold() {
    engine_.setHeld(helixInTheWay());
    colorsValidFrom_ =
        helixInTheWay() ? Time::max() : std::chrono::steady_clock::now() + kWindowsSettle;
}

void App::trackFinger(SurfaceId surface, const TouchEvent& event) {
    if (event.action == TouchAction::Down) {
        fingers_[surface] = {std::chrono::steady_clock::now(), event.screen};
    } else if (event.action != TouchAction::Move) {
        fingers_.erase(surface);
    }
    updateHold();
}

// Un clic injecté juste quand l'utilisateur pose le doigt annule son toucher : il n'y est pour
// rien, et son appui doit compter. Le menu n'est pas concerné, le moteur y est déjà suspendu.
bool App::cancelledByUs(SurfaceId surface, const TouchEvent& event) const {
    const auto finger = fingers_.find(surface);
    return event.action == TouchAction::Cancel && finger != fingers_.end() && engine_.running() &&
           surface != kMenuSurface &&
           std::chrono::steady_clock::now() - finger->second.since < kOurCancelDelay &&
           length(event.screen - finger->second.from) < kStillFinger * density_;
}

// Vrai si un dessin posé en `at` déborde sur le point où un curseur lit l'écran.
bool App::blursColor(Point at, int exceptCursor) const {
    const float reach = kMarkReach / 48 * CursorView::windowSize(density_, config_.cursorSize).w;
    return std::any_of(config_.cursors.begin(), config_.cursors.end(), [&](const Cursor& other) {
        return other.id != exceptCursor && other.enabled && other.watch.rule != ScreenRule::Off &&
               length(onScreen(other, screen_) - at) < reach;
    });
}

bool App::pathsShown() const {
    return cursorsShown() && std::any_of(config_.cursors.begin(), config_.cursors.end(),
                                         [](const Cursor& cursor) { return cursor.swipes(); });
}

// Vrai si une trajectoire passe là où un autre curseur lit l'écran.
bool App::pathsBlurColor() const {
    const float reach = kPathReach / 48 * CursorView::windowSize(density_, config_.cursorSize).w;
    for (const Cursor& swipe : config_.cursors) {
        if (!swipe.swipes()) continue;
        const Point from = onScreen(swipe, screen_);
        const Point to = swipeEnd(swipe, screen_);
        for (const Cursor& other : config_.cursors) {
            if (other.id == swipe.id || !other.enabled || !other.watch.active()) continue;
            if (distanceToSegment(onScreen(other, screen_), from, to) < reach) return true;
        }
    }
    return false;
}

void App::drawPaths(Canvas& canvas) const {
    canvas.clear({0, 0, 0, 0});
    const float u = CursorView::windowSize(density_, config_.cursorSize).w / 48;
    for (const Cursor& cursor : config_.cursors) {
        if (!cursor.swipes()) continue;
        Color color = markOf(cursor, config_).ring;
        if (cursor.tint == 0 && engine_.running()) color = theme::kBlueHigh;
        drawTrajectory(canvas, {onScreen(cursor, screen_), swipeEnd(cursor, screen_),
                                color.fade(cursor.enabled ? 1.f : 0.45f)}, u);
    }
}

void App::placePanel(bool animate) {
    if (screen_.w <= 0) return;
    dock_.setSize(PanelView::windowSize(panelUnit(), config_, filming(), pillWindow_));
    dock_.settle(config_, cursorPoints(), animate && animate_);
    updatePlan();
    platform_->syncWindows();
    platform_->requestFrame(kPanelSurface);
}

ClickPlan App::plan() const {
    ClickPlan plan = makePlan(config_, screen_);
    if (overlayShown()) {
        std::erase_if(plan, [panel = dock_.bounds()](const CursorPlan& cursor) {
            // Celui qui suit une image ou un texte clique ailleurs que sous lui : ImageWatch et
            // TextWatch y veillent.
            return panel.contains(cursor.at) && !cursor.watch.clicksOnTarget();
        });
    }
    return plan;
}

void App::updatePlan() {
    if (screen_.w <= 0) return;
    ClickPlan next = plan();
    wantsScreen_ = std::any_of(next.begin(), next.end(), [](const CursorPlan& cursor) {
        return cursor.watch.active();
    });
    wantsNodes_ = std::any_of(next.begin(), next.end(), [](const CursorPlan& cursor) {
        return cursor.method == ClickMethod::Direct;
    });
    colors_.setPlan(next, screen_);
    images_.setPlan(next, screen_, overlayShown() ? dock_.bounds() : Rect{},
                    [this](int id) { return pictures_.find(id); });
    texts_.setPlan(next, screen_, overlayShown() ? dock_.bounds() : Rect{});
    engine_.update(std::move(next));
    updateWatch();
}

void App::updateWatch() {
    // Rien n'est lu, ni l'écran ni les boutons, tant que les clics sont arrêtés. Le moteur peut
    // s'arrêter ou repartir pendant l'appel : on revérifie jusqu'à ce que la demande corresponde.
    bool running = false;
    do {
        running = engine_.running();
        platform_->watchScreen(running && wantsScreen_);
        platform_->setNodeAccess(running && wantsNodes_);
    } while (running != engine_.running());
}

void App::updateTouchPause() {
    engine_.setTouchPause(Millis{config_.pauseOnTouch ? config_.resumeAfter.ms : 0});
}

void App::configChanged(bool save) {
    updateTouchPause();
    placePanel(false);
    if (save) {
        saveConfig(config_, configPath_);
        pictures_.clean(config_);
    }
    refresh();
}

void App::refresh() {
    std::vector<int> visible;
    if (cursorsShown()) {
        for (const Cursor& cursor : config_.cursors) visible.push_back(cursor.id);
    }
    updateHold();
    platform_->syncWindows();
    for (const SurfaceId s :
         {kHomeSurface, kPanelSurface, kMenuSurface, kPickerSurface, kBannerSurface}) {
        platform_->requestFrame(s);
    }
    for (const int id : visible) requestCursorFrames(id);
    feedback_.setVisible(std::move(visible));
}

void App::engineStopped() {
    updateWatch();
    platform_->syncWindows();
    platform_->requestFrame(kHomeSurface);
    platform_->requestFrame(kPanelSurface);
    for (const int id : feedback_.visible()) requestCursorFrames(id);
}

float App::frameTime(SurfaceId surface) {
    Time& last = lastFrame_[surface];
    const Time now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float>(now - last).count();
    last = now;
    // Première image après une pause : on repart d'un pas normal, sans saut.
    return dt > 0.1f ? 1.f / 60.f : dt;
}

}  // namespace helix
