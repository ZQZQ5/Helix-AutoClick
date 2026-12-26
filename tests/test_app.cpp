// L'assemblage complet, avec un faux Android : configuration, moteur, vues et fenêtres.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>

#include "app/app.h"
#include "app/placement.h"
#include "support/check.h"
#include "support/fakes.h"
#include "ui/menu/cursor_page.h"
#include "ui/menu/clicker_page.h"
#include "ui/menu/general_page.h"
#include "ui/menu/host.h"
#include "ui/menu/menu_view.h"
#include "ui/menu/profiles_page.h"
#include "ui/menu/scenario_page.h"

using namespace helix;
using namespace helix::testing::panel;
using namespace std::chrono_literals;

namespace {

// Exécute les gestes, et note ce qui est demandé.
class FakePlatform final : public testing::NoPlatform {
public:
    bool dispatchGesture(const Gesture& gesture) override {
        {
            std::lock_guard lock(mutex_);
            for (const Stroke& stroke : gesture.strokes) strokes_.push_back(stroke);
        }
        if (App* target = app) {
            std::this_thread::sleep_for(gesture.length());
            target->gestureFinished(gesture.id, true);
        }
        return true;
    }
    void watchScreen(bool on) override { watching = on; }
    void callBack() override { ++callBacks; }
    void setNodeAccess(bool on) override { nodeAccess = on; }
    void directClick(const DirectClick& click) override {
        ++directClicks;
        // Comme le vrai : la réponse vient d'un autre thread, jamais pendant l'appel.
        std::lock_guard lock(mutex_);
        answers_.emplace_back([this, id = click.cursorId, wait = click.delay] {
            std::this_thread::sleep_for(wait + 3ms);
            if (App* target = app) target->directFinished(id, directResult);
        });
    }
    // À appeler avant de détruire l'appli.
    void waitForAnswers() {
        std::vector<std::thread> pending;
        {
            std::lock_guard lock(mutex_);
            pending.swap(answers_);
        }
        for (std::thread& answer : pending) answer.join();
    }
    void captureForPick(bool withText) override {
        ++picks;
        textAsked = withText;
    }
    void takeScreenshot(int quality) override { ++shots, shotQuality = quality; }
    void pauseRecording(bool on) override { pauses.push_back(on); }
    bool canRecordScreen() const override { return canRecord; }
    void startRecording(const Recording& options) override { recordings.push_back(options); }
    void stopRecording() override { ++recordingStops; }
    void checkForUpdate() override { ++updateChecks; }
    void openHome() override { ++homeOpenings; }
    void watchApps(bool on) override { watchingApps = on; }
    void askAppInFront() override { ++appQuestions; }
    void installUpdate(const Release& release) override { installed.push_back(release.version); }

    std::vector<Stroke> strokes() const {
        std::lock_guard lock(mutex_);
        return strokes_;
    }

    std::atomic<App*> app{nullptr};
    std::atomic<bool> watching{false};
    std::atomic<bool> nodeAccess{false};
    std::atomic<int> directClicks{0};
    std::atomic<DirectResult> directResult{DirectResult::Clicked};
    std::atomic<int> callBacks{0};
    int picks = 0;
    bool textAsked = false;
    int shots = 0;
    int shotQuality = 0;
    std::vector<bool> pauses;
    bool canRecord = true;
    std::vector<Recording> recordings;
    int recordingStops = 0;
    int updateChecks = 0;
    int homeOpenings = 0;
    bool watchingApps = false;
    int appQuestions = 0;
    std::vector<Version> installed;

private:
    mutable std::mutex mutex_;
    std::vector<Stroke> strokes_;
    std::vector<std::thread> answers_;
};

constexpr float kDensity = 3;
constexpr Size kPhone{1080, 2400};
// Le menu est dessiné plus petit : toute une page tient sans défiler, même avec 30 curseurs.
constexpr float kMenuDensity = 1;

struct Fixture {
    std::string path = std::string(testing::current()) + ".config.txt";
    FakePlatform* platform = nullptr;
    std::unique_ptr<App> app;
    Size screen = kPhone;

    explicit Fixture(const Config& config = visible()) {
        CHECK(saveConfig(config, path));
        launch();
    }
    ~Fixture() {
        close();
        std::remove(path.c_str());
    }

    static Config visible() {
        Config config;
        config.overlayVisible = true;
        return config;
    }

    void launch(Language system = Language::French) {
        auto fake = std::make_unique<FakePlatform>();
        platform = fake.get();
        app = std::make_unique<App>(std::move(fake), std::make_unique<testing::BlockText>(), path,
                                    system);
        platform->app = app.get();
        app->setAnimated(false);
        app->setScreen(screen, {}, kDensity);
        app->setServiceConnected(true);
        redraw();
    }
    void close() {
        if (!app) return;
        app->stopClicking();
        std::this_thread::sleep_for(80ms);  // Laisse finir un geste en cours.
        platform->waitForAnswers();
        app.reset();
    }

    Config saved() const { return loadConfig(path, {}); }

    const WindowSpec* window(SurfaceId surface) {
        windows = app->windows();
        for (const WindowSpec& w : windows) {
            if (w.surface == surface) return &w;
        }
        return nullptr;
    }
    std::vector<WindowSpec> cursorWindows() {
        std::vector<WindowSpec> found;
        for (const WindowSpec& w : app->windows()) {
            if (w.surface >= kFirstCursorSurface) found.push_back(w);
        }
        return found;
    }
    bool running() {
        const auto cursors = cursorWindows();
        return !cursors.empty() && !cursors.front().touchable;
    }

    void paint(SurfaceId surface, Size size, float density = kDensity) {
        const int w = static_cast<int>(size.w);
        const int h = static_cast<int>(size.h);
        pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
        Canvas canvas(pixels.data(), w, h, static_cast<std::size_t>(w) * 4);
        app->draw(surface, canvas, density, 1);
    }
    void redraw() {
        paint(kHomeSurface, screen);
        for (const WindowSpec& w : app->windows()) paint(w.surface, {w.bounds.w, w.bounds.h});
    }

    void touch(SurfaceId surface, TouchAction action, Point local) {
        const WindowSpec* w = window(surface);
        const Point origin = w ? Point{w->bounds.x, w->bounds.y} : Point{};
        app->touch(surface, {action, local, origin + local});
    }
    void press(SurfaceId surface, Point local) {
        touch(surface, TouchAction::Down, local);
        touch(surface, TouchAction::Up, local);
    }
    void tap(SurfaceId surface, Point local) {
        press(surface, local);
        redraw();
    }
    void tapPanel(Point button) {
        CHECK(window(kPanelSurface) != nullptr);
        tap(kPanelSurface, button * kDensity);
    }
    enum class Page { General, Clicker, Cursor };
    // Où toucher une ligne du menu ouvert sur cette page : un second hôte dans le même état le dit.
    Point menuRow(Page page, Text label, int cursor = 0, const Release* release = nullptr) {
        paint(kMenuSurface, screen, kMenuDensity);
        testing::NoActions silent;
        TextEngine text(std::make_unique<testing::BlockText>());
        menu::Host twin(text, silent);
        twin.open(std::make_unique<menu::GeneralPage>(twin, silent));
        if (page != Page::General) twin.push(std::make_unique<menu::ClickerPage>(twin, silent));
        if (cursor > 0) twin.push(std::make_unique<menu::CursorPage>(twin, silent, cursor));
        if (scenario > 0) twin.push(std::make_unique<menu::ScenarioPage>(twin, silent, scenario));
        const Config config = saved();
        const Strings strings(config.language);
        UpdateFlow update(platform->appVersion());
        if (release) update.found(*release);
        const auto layout = twin.layout({screen, kMenuDensity, 1},
                                        {true, false, false, true, config, strings, &update});
        const auto* row = layout.find(label == Text::ScenarioNumber ? strings(label, "1") : strings(label));
        CHECK(row != nullptr);
        return row ? row->zones[zone].center() : Point{};
    }
    // De même, sur la page du premier scénario.
    int scenario = 0;
    std::size_t zone = 0;
    void tapScenario(Text label, std::size_t option = 0) {
        // Rouverte à chaque fois : une carte qui a grandi n'est plus centrée comme une neuve.
        if (window(kMenuSurface)) press(kMenuSurface, {5, 5});
        openClicker();
        press(kMenuSurface, menuRow(Page::Clicker, Text::ScenarioNumber));
        scenario = saved().scenarios.front().id;
        zone = option;
        const Point at = menuRow(Page::Clicker, label);
        scenario = 0;
        zone = 0;
        press(kMenuSurface, at);
    }
    Strings strings() const { return Strings(saved().language); }
    // Où toucher une ligne de la page des configs, ouverte alors que `front` est affichée.
    Point profilesRow(const std::string& label, const AppInfo& front) {
        paint(kMenuSurface, screen, kMenuDensity);
        testing::NoActions silent;
        TextEngine text(std::make_unique<testing::BlockText>());
        menu::Host twin(text, silent);
        twin.open(std::make_unique<menu::GeneralPage>(twin, silent));
        twin.push(std::make_unique<menu::ClickerPage>(twin, silent));
        twin.push(std::make_unique<menu::ProfilesPage>(twin, silent));
        const Config config = saved();
        const Strings words(config.language);
        const UpdateFlow update(platform->appVersion());
        const auto layout = twin.layout({screen, kMenuDensity, 1},
                                        {true, false, false, true, config, words, &update, true,
                                         false, &front});
        const auto* row = layout.find(label);
        CHECK(row != nullptr);
        return row ? row->zones.front().center() : Point{};
    }
    // Maintient le premier curseur jusqu'à l'ouverture de ses réglages.
    void holdCursor() {
        const SurfaceId cursor = cursorWindows().front().surface;
        const Rect bounds = window(cursor)->bounds;
        const Point middle{bounds.w / 2, bounds.h / 2};
        touch(cursor, TouchAction::Down, middle);
        for (int i = 0; i < 50 && window(kMenuSurface) == nullptr; ++i) {
            std::this_thread::sleep_for(16ms);
            paint(cursor, {bounds.w, bounds.h});
        }
        CHECK(window(kMenuSurface) != nullptr);
        touch(cursor, TouchAction::Up, middle);
        paint(kMenuSurface, screen, kMenuDensity);
    }
    void openClicker() {
        press(kPanelSurface, kSettings * kDensity);
        press(kMenuSurface, menuRow(Page::General, Text::Clicker));
    }
    // Comme l'utilisateur : l'engrenage, « Autoclick », « Ajouter un curseur », puis un appui à côté du menu.
    void addCursor() {
        openClicker();
        press(kMenuSurface, menuRow(Page::Clicker, Text::AddCursor));
        press(kMenuSurface, {5, 5});
        CHECK(window(kMenuSurface) == nullptr);
        redraw();
    }
    // « Afficher le panneau », dans la barre en bas de l'écran principal.
    void tapShowPanel() { tap(kHomeSurface, {screen.w / 4, screen.h - (20 + 28) * kDensity}); }

    void drag(SurfaceId surface, Point to) {
        const Rect from = window(surface)->bounds;
        const Point grab{from.w / 2, from.h / 2};
        const Point start = Point{from.x, from.y} + grab;
        app->touch(surface, {TouchAction::Down, grab, start});
        app->touch(surface, {TouchAction::Move, grab, start + (to - start) * 0.5f});
        app->touch(surface, {TouchAction::Move, grab, to});
        app->touch(surface, {TouchAction::Up, grab, to});
        redraw();
    }

    std::vector<WindowSpec> windows;
    std::vector<std::uint32_t> pixels;
};

bool coversCursor(const std::vector<WindowSpec>& windows) {
    const auto panel = std::find_if(windows.begin(), windows.end(), [](const WindowSpec& w) {
        return w.surface == kPanelSurface;
    });
    return panel != windows.end() &&
           std::any_of(windows.begin(), windows.end(), [&](const WindowSpec& w) {
               return w.surface >= kFirstCursorSurface && panel->bounds.contains(w.bounds.center());
           });
}

ScreenImage solid(std::vector<std::uint32_t>& pixels, Size size, std::uint32_t rgb) {
    const std::uint32_t value =
        0xFF000000u | (rgb & 0xFF) << 16 | (rgb & 0xFF00) | (rgb >> 16 & 0xFF);
    const auto count = static_cast<std::size_t>(size.w) * static_cast<std::size_t>(size.h);
    pixels.assign(count, value);
    return {pixels.data(), static_cast<int>(size.w), static_cast<int>(size.h),
            static_cast<std::size_t>(size.w) * 4};
}

}  // namespace

TEST(hidingStopsClicking) {
    Fixture f;
    f.tapPanel(kRun);
    CHECK(f.running());
    std::this_thread::sleep_for(600ms);
    CHECK(f.platform->strokes().size() >= 3);
    f.tapShowPanel();
    CHECK(f.app->windows().empty());
    std::this_thread::sleep_for(100ms);
    const auto after = f.platform->strokes().size();
    std::this_thread::sleep_for(300ms);
    CHECK_EQ(f.platform->strokes().size(), after);
    f.tapShowPanel();  // Réafficher ne relance pas les clics.
    CHECK(!f.running());
    std::this_thread::sleep_for(400ms);
    CHECK_EQ(f.platform->strokes().size(), after);

    f.tapPanel(kHide);
    CHECK(f.app->windows().empty());
    CHECK(!f.saved().overlayVisible);
}

TEST(stopWorksOnTouchDown) {
    Fixture f;
    f.tapPanel(kRun);
    CHECK(f.running());
    f.touch(kPanelSurface, TouchAction::Down, kRun * kDensity);
    CHECK(!f.running());
    f.touch(kPanelSurface, TouchAction::Cancel, kRun * kDensity);
    CHECK(!f.running());
}

TEST(clicksBothHalvesOfASplitScreen) {
    Fixture f;
    f.addCursor();
    CHECK_EQ(f.cursorWindows().size(), 2u);
    f.drag(f.cursorWindows()[0].surface, {300, 500});    // Appli du haut.
    f.drag(f.cursorWindows()[1].surface, {700, 1900});   // Appli du bas.
    f.tapPanel(kRun);
    std::this_thread::sleep_for(900ms);
    f.app->stopClicking();
    int top = 0;
    int bottom = 0;
    for (const Stroke& s : f.platform->strokes()) {
        (s.at.y < 1200 ? top : bottom)++;
        CHECK(std::fabs(s.at.y - (s.at.y < 1200 ? 500.f : 1900.f)) < 2);
    }
    CHECK(top >= 4 && bottom >= 4);
    CHECK(std::abs(top - bottom) <= 1);  // Les deux avancent ensemble.
}

TEST(newCursorsNeverOverlap) {
    Fixture f;
    for (std::size_t i = 0; i < kMaxCursors + 3; ++i) f.addCursor();
    const auto cursors = f.cursorWindows();
    CHECK_EQ(cursors.size(), kMaxCursors);
    for (std::size_t a = 0; a < cursors.size(); ++a) {
        const Point at = cursors[a].bounds.center();
        CHECK(at.x > 0 && at.y > 0 && at.x < f.screen.w && at.y < f.screen.h);
        for (std::size_t b = a + 1; b < cursors.size(); ++b) {
            CHECK(length(at - cursors[b].bounds.center()) > 40 * kDensity);
        }
    }
    CHECK(!coversCursor(f.app->windows()));
    CHECK_EQ(f.saved().cursors.size(), kMaxCursors);
}

TEST(holdingACursorOpensItsMenu) {
    Fixture f;
    const SurfaceId cursor = f.cursorWindows().front().surface;
    const Rect bounds = f.window(cursor)->bounds;
    f.touch(cursor, TouchAction::Down, {bounds.w / 2, bounds.h / 2});
    CHECK(f.window(kMenuSurface) == nullptr);
    for (int i = 0; i < 50 && f.window(kMenuSurface) == nullptr; ++i) {
        std::this_thread::sleep_for(16ms);
        f.paint(cursor, {bounds.w, bounds.h});
    }
    CHECK(f.window(kMenuSurface) != nullptr);
    f.touch(cursor, TouchAction::Up, {bounds.w / 2, bounds.h / 2});
    CHECK(f.window(kMenuSurface) != nullptr);
}

TEST(menuPausesClicking) {
    Fixture f;
    f.tapPanel(kRun);
    std::this_thread::sleep_for(500ms);
    f.tapPanel(kSettings);
    CHECK(f.window(kMenuSurface) != nullptr);
    CHECK(f.app->windows().back().surface == kMenuSurface);  // Au-dessus de tout.
    std::this_thread::sleep_for(100ms);
    const auto paused = f.platform->strokes().size();
    CHECK(paused > 0);
    std::this_thread::sleep_for(300ms);
    CHECK_EQ(f.platform->strokes().size(), paused);
    f.tap(kMenuSurface, {f.screen.w / 2, 10 * kDensity});  // Toucher à côté ferme.
    CHECK(f.window(kMenuSurface) == nullptr);
    std::this_thread::sleep_for(500ms);
    CHECK(f.platform->strokes().size() > paused);
}

TEST(compactHidesCursorsAndKeepsClicking) {
    Fixture f;
    f.tapPanel(kRun);
    const Rect open = f.window(kPanelSurface)->bounds;
    std::this_thread::sleep_for(400ms);
    f.tapPanel(kLogo);
    f.redraw();
    const Rect pill = f.window(kPanelSurface)->bounds;
    CHECK(f.cursorWindows().empty());
    CHECK(pill.h * 3 < open.h);
    CHECK_EQ(pill.right(), open.right());
    CHECK_EQ(pill.y, open.y);  // Le logo ne saute pas.
    const auto before = f.platform->strokes().size();
    std::this_thread::sleep_for(500ms);
    CHECK(f.platform->strokes().size() >= before + 3);
    f.tap(kPanelSurface, {pill.w / 2, pill.h / 2});
    CHECK_EQ(f.window(kPanelSurface)->bounds.h, open.h);
    CHECK(f.running());
}

TEST(everyCursorClicksBehindThePill) {
    Fixture f;
    f.addCursor();
    f.addCursor();
    f.tapPanel(kRun);
    f.tapPanel(kLogo);
    CHECK(f.cursorWindows().empty());
    const auto clicksOfEach = [&] {
        const auto before = f.platform->strokes().size();
        std::this_thread::sleep_for(700ms);
        std::map<int, int> clicks;
        const auto strokes = f.platform->strokes();
        for (std::size_t i = before; i < strokes.size(); ++i) ++clicks[strokes[i].cursorId];
        return clicks;
    };
    for (auto clicks = clicksOfEach(); const int id : {1, 2, 3}) CHECK(clicks[id] >= 3);
    CHECK(f.cursorWindows().empty());

    const Rect pill = f.window(kPanelSurface)->bounds;
    f.tap(kPanelSurface, {pill.w / 2, pill.h / 2});
    CHECK_EQ(f.cursorWindows().size(), 3u);
    CHECK(f.running());
    for (auto clicks = clicksOfEach(); const int id : {1, 2, 3}) CHECK(clicks[id] >= 3);
}

TEST(windowsFitEveryScreen) {
    struct Device {
        const char* name;
        Size size;
        float density;
    };
    const Device devices[] = {
        {"petit telephone", {480, 800}, 1.5f},       {"telephone", {1080, 2400}, 2.625f},
        {"telephone paysage", {2408, 1080}, 3.f},    {"telephone QHD", {1440, 3200}, 4.f},
        {"pliable ferme", {904, 2316}, 2.625f},      {"pliable ouvert", {1812, 2176}, 2.625f},
        {"tablette", {1600, 2560}, 2.f},             {"tablette paysage", {2560, 1600}, 2.f},
        {"ecran de bureau", {3840, 2160}, 2.f},
    };
    Fixture f;
    for (int i = 0; i < 5; ++i) f.addCursor();
    for (const Device& d : devices) {
        f.app->setScreen(d.size, {}, d.density);
        bool ok = !coversCursor(f.app->windows());
        for (const WindowSpec& w : f.app->windows()) {
            const Point c = w.bounds.center();
            ok = ok && c.x >= 0 && c.y >= 0 && c.x < d.size.w && c.y < d.size.h;
            if (w.surface != kPanelSurface) continue;
            ok = ok && w.bounds.x >= 0 && w.bounds.y >= 0 && w.bounds.right() <= d.size.w &&
                 w.bounds.bottom() <= d.size.h;
        }
        if (!ok) std::printf("  ecran : %s\n", d.name);
        CHECK(ok);
    }
}

TEST(panelNeverRestsOnACursor) {
    Fixture f;
    const auto panelCenter = [&] { return f.window(kPanelSurface)->bounds.center(); };
    f.drag(f.cursorWindows().front().surface, panelCenter());
    CHECK(!coversCursor(f.app->windows()));
    f.drag(kPanelSurface, f.cursorWindows().front().bounds.center());
    CHECK(!coversCursor(f.app->windows()));

    // Un curseur de chaque côté, à la même hauteur : il faut changer de hauteur.
    Config config = Fixture::visible();
    config.cursors.front().position = {0.05f, 0.2f};
    config.addCursor({0.95f, 0.2f});
    Fixture g(config);
    CHECK(!coversCursor(g.app->windows()));
}

TEST(everythingSurvivesARestart) {
    Fixture f;
    f.addCursor();
    f.drag(f.cursorWindows()[1].surface, {200, 1500});
    const auto before = f.app->windows();
    f.close();
    f.launch();
    const auto after = f.app->windows();
    CHECK_EQ(after.size(), before.size());
    for (std::size_t i = 0; i < std::min(before.size(), after.size()); ++i) {
        CHECK_EQ(after[i].surface, before[i].surface);
        CHECK(length(after[i].bounds.center() - before[i].bounds.center()) < 2);
    }
    CHECK(!f.running());  // Un redémarrage ne relance jamais les clics tout seul.
}

TEST(phoneLanguageUntilChosen) {
    Fixture f;
    f.close();
    std::remove(f.path.c_str());
    f.launch(Language::English);
    f.tapShowPanel();
    CHECK(f.saved().language == Language::English);
    f.close();
    f.launch(Language::French);  // Le téléphone change de langue : le choix reste.
    f.tapShowPanel();
    CHECK(f.saved().language == Language::English);
}

TEST(clicksOnlyOnTheRightColor) {
    Config config = Fixture::visible();
    config.cursors.front().watch = {ScreenRule::Is, 0x20C040, 10, true};
    config.cursors.front().watch.settle = {};  // L'attente après un clic a ses propres tests.
    Fixture f(config);
    CHECK(!f.platform->watching);
    f.tapPanel(kRun);
    CHECK(f.platform->watching);
    std::vector<std::uint32_t> pixels;
    const auto show = [&](std::uint32_t rgb) {
        f.app->watchCaptured(solid(pixels, f.screen, rgb), std::chrono::steady_clock::now());
        std::this_thread::sleep_for(250ms);
        return f.platform->strokes().size();
    };
    CHECK_EQ(show(0x20C040), 0u);  // Trop tôt : Helix est peut-être encore sur l'image.
    std::this_thread::sleep_for(500ms);
    CHECK_EQ(show(0xC02020), 0u);
    CHECK_EQ(show(0x22BE44), 1u);  // Presque la même teinte : dans la tolérance.
    CHECK_EQ(show(0xC02020), 1u);
    CHECK_EQ(show(0x20C040), 2u);
    f.app->stopClicking();
    CHECK(!f.platform->watching);
}

TEST(colorUnderTheCursorIsTakenByDefault) {
    Config config = Fixture::visible();
    config.cursors.front().watch.rule = ScreenRule::Is;  // Aucune couleur choisie encore.
    Fixture f(config);
    f.holdCursor();
    CHECK_EQ(f.platform->picks, 1);
    for (const WindowSpec& w : f.app->windows()) CHECK_EQ(w.opacity, 0);

    std::vector<std::uint32_t> pixels;
    const ScreenImage turned = solid(pixels, {f.screen.h, f.screen.w}, 0xABCDEF);
    f.app->pickCaptured(&turned);  // Prise avant une rotation : elle montre un autre endroit.
    CHECK(!f.saved().cursors.front().watch.chosen);
    for (const WindowSpec& w : f.app->windows()) CHECK_EQ(w.opacity, 100);

    f.press(kMenuSurface, {5, 5});
    f.holdCursor();  // Toujours pas de couleur : nouvel essai.
    CHECK_EQ(f.platform->picks, 2);
    const ScreenImage shot = solid(pixels, f.screen, 0x12AB34);
    f.app->pickCaptured(&shot);
    CHECK(f.saved().cursors.front().watch == (ScreenCondition{ScreenRule::Is, 0x12AB34, 10, true, true}));
    CHECK(f.window(kMenuSurface) != nullptr);  // Le menu revient où il était.
    CHECK(f.window(kPickerSurface) == nullptr);

    // Une réponse tardive ou en double ne doit rien changer.
    const ScreenImage late = solid(pixels, f.screen, 0x336699);
    f.app->pickCaptured(&late);
    f.app->pickCaptured(nullptr);
    CHECK_EQ(f.saved().cursors.front().watch.rgb, 0x12AB34u);

    // Une couleur choisie n'est jamais remplacée d'office…
    f.press(kMenuSurface, {5, 5});
    f.holdCursor();
    CHECK_EQ(f.platform->picks, 2);

    // … mais se reprend sous le curseur quand on le demande, sans quitter le menu.
    f.press(kMenuSurface, f.menuRow(Fixture::Page::Cursor, Text::TakeColor, 1));
    CHECK_EQ(f.platform->picks, 3);
    for (const WindowSpec& w : f.app->windows()) CHECK_EQ(w.opacity, 0);
    const ScreenImage again = solid(pixels, f.screen, 0x778899);
    f.app->pickCaptured(&again);
    CHECK_EQ(f.saved().cursors.front().watch.rgb, 0x778899u);
    CHECK(f.window(kMenuSurface) != nullptr);
    CHECK(f.window(kPickerSurface) == nullptr);
}

TEST(colorPickerFromTheMenu) {
    Config config = Fixture::visible();
    config.cursors.front().watch = {ScreenRule::Is, 0x111111, 10, true, true};
    Fixture f(config);
    std::vector<std::uint32_t> pixels;
    const auto open = [&](std::uint32_t shown) {
        f.holdCursor();
        f.press(kMenuSurface, f.menuRow(Fixture::Page::Cursor, Text::PickColor, 1));
        const ScreenImage shot = solid(pixels, f.screen, shown);
        f.app->pickCaptured(&shot);
        CHECK(f.window(kPickerSurface) != nullptr);
        CHECK(f.app->windows().back().surface == kPickerSurface);  // Au-dessus du menu.
    };
    // Balaie l'écran de bas en haut dans une colonne, jusqu'au bouton qui ferme la pipette. Vise
    // d'abord le milieu à chaque fois, car la barre change de côté quand on vise en bas.
    const auto closeWith = [&](float column) {
        for (float y = f.screen.h - 1; y > 0 && f.window(kPickerSurface); y -= 30) {
            f.paint(kPickerSurface, f.screen);
            f.press(kPickerSurface, {f.screen.w / 2, f.screen.h * 0.4f});
            f.press(kPickerSurface, {f.screen.w * column, y});
        }
        CHECK(f.window(kPickerSurface) == nullptr);
        CHECK(f.window(kMenuSurface) != nullptr);
        f.press(kMenuSurface, {5, 5});
    };
    open(0x445566);
    closeWith(0.3f);  // Annuler.
    CHECK_EQ(f.saved().cursors.front().watch.rgb, 0x111111u);
    open(0x445566);
    closeWith(0.7f);  // Valider.
    CHECK_EQ(f.saved().cursors.front().watch.rgb, 0x445566u);

    open(0x778899);
    f.app->setScreen({2400, 1080}, {}, kDensity);  // L'image figée ne correspond plus.
    CHECK(f.window(kPickerSurface) == nullptr);
    CHECK_EQ(f.saved().cursors.front().watch.rgb, 0x445566u);
}

TEST(helixNeverClicksItself) {
    // Paysage bas : avec un curseur près de chaque bord, le panneau n'a aucune place libre.
    Config config = Fixture::visible();
    config.timing.interval = {20, Unit::Milliseconds};
    config.cursors.front().position = {0.05f, 0.5f};
    config.addCursor({0.95f, 0.5f});
    Fixture f(config);
    f.screen = {2400, 1080};
    f.app->setScreen(f.screen, {}, kDensity);
    f.redraw();
    CHECK(coversCursor(f.app->windows()));  // Le cas voulu : un curseur reste dessous.
    f.tapPanel(kRun);
    std::this_thread::sleep_for(700ms);
    f.app->stopClicking();
    const Rect panel = f.window(kPanelSurface)->bounds;
    const auto strokes = f.platform->strokes();
    CHECK(!strokes.empty());  // Le curseur resté à découvert clique, l'autre non.
    for (const Stroke& s : strokes) CHECK(!panel.contains(s.at));
}

TEST(ownClicksDoNotDriveTheHomeScreen) {
    // Curseur posé sur la roue crantée du bas : la suivre rouvrirait le menu sans fin.
    Config config = Fixture::visible();
    config.cursors.front().position = {1 - (20 + 28) * kDensity / kPhone.w,
                                       1 - (20 + 28) * kDensity / kPhone.h};
    Fixture f(config);
    const Point at = f.cursorWindows().front().bounds.center();
    const auto click = [&] {
        f.app->touch(kHomeSurface, {TouchAction::Down, at, at});
        f.app->touch(kHomeSurface, {TouchAction::Up, at, at});
    };
    f.tapPanel(kRun);
    click();
    CHECK(f.window(kMenuSurface) == nullptr);
    f.app->stopClicking();
    click();  // À l'arrêt, au même endroit, c'est bien le doigt de l'utilisateur.
    CHECK(f.window(kMenuSurface) != nullptr);
}

TEST(onlyOurOwnCancelCountsAsATap) {
    Fixture f;
    f.tapPanel(kRun);
    const Point logo = kLogo * kDensity;
    // Notre clic annule le toucher à peine commencé : l'appui compte.
    f.touch(kPanelSurface, TouchAction::Down, logo);
    f.touch(kPanelSurface, TouchAction::Cancel, logo);
    CHECK(f.saved().compact);
    f.redraw();
    const Rect pill = f.window(kPanelSurface)->bounds;
    f.tap(kPanelSurface, {pill.w / 2, pill.h / 2});
    CHECK(!f.saved().compact);
    // Le système annule plus tard, pour un geste à lui : rien ne doit se passer.
    f.touch(kPanelSurface, TouchAction::Down, logo);
    std::this_thread::sleep_for(260ms);
    f.touch(kPanelSurface, TouchAction::Cancel, logo);
    CHECK(!f.saved().compact);
}

TEST(clicksWaitForEveryFinger) {
    Config config = Fixture::visible();
    config.addCursor({0.5f, 0.7f});
    Fixture f(config);
    f.tapPanel(kRun);
    const Point logo = kLogo * kDensity;
    const Point nowhere{f.screen.w / 2, 700};
    const auto quiet = [&] {
        std::this_thread::sleep_for(100ms);
        const auto before = f.platform->strokes().size();
        std::this_thread::sleep_for(350ms);
        return f.platform->strokes().size() == before;
    };
    f.touch(kPanelSurface, TouchAction::Down, logo);
    f.touch(kHomeSurface, TouchAction::Down, nowhere);
    f.touch(kPanelSurface, TouchAction::Move, logo);
    f.touch(kHomeSurface, TouchAction::Up, nowhere);
    CHECK(quiet());  // Un doigt est encore sur le panneau.
    std::this_thread::sleep_for(200ms);
    f.touch(kPanelSurface, TouchAction::Cancel, logo);
    CHECK(!quiet());
}

TEST(sameScreenAgainKeepsTheDrag) {
    Fixture f;
    const Rect from = f.window(kPanelSurface)->bounds;
    const Point grab = kLogo * kDensity;
    const Point start = Point{from.x, from.y} + grab;
    const Point to{200, 1500};
    f.app->touch(kPanelSurface, {TouchAction::Down, grab, start});
    f.app->touch(kPanelSurface, {TouchAction::Move, grab, to});
    f.app->setScreen(f.screen, {}, kDensity);  // La fréquence d'écran a changé, rien d'autre.
    f.app->touch(kPanelSurface, {TouchAction::Up, grab, to});
    CHECK(!f.saved().panelOnRight);
}

TEST(rotationRoundTripKeepsThePanelPlace) {
    Config config = Fixture::visible();
    config.cursors.front().position = {0.95f, 0.5f};
    Fixture f(config);
    const Rect before = f.window(kPanelSurface)->bounds;
    f.app->setScreen({2400, 1080}, {}, kDensity);
    CHECK(!coversCursor(f.app->windows()));
    f.app->setScreen(kPhone, {}, kDensity);
    CHECK_EQ(f.window(kPanelSurface)->bounds.x, before.x);
    CHECK_EQ(f.window(kPanelSurface)->bounds.y, before.y);
    CHECK(f.saved().panelOnRight);
}

TEST(neighboursDoNotHideAWatchedColor) {
    Config config = Fixture::visible();
    config.cursors.front().position = {0.5f, 0.5f};
    config.cursors.front().watch.rule = ScreenRule::Is;
    config.addCursor({0.52f, 0.5f});  // 7 dp plus loin.
    config.addCursor({0.2f, 0.8f});
    Fixture f(config);
    for (const WindowSpec& w : f.cursorWindows()) CHECK_EQ(w.opacity, 100);
    f.tapPanel(kRun);
    const auto cursors = f.cursorWindows();
    CHECK_EQ(cursors[0].opacity, 100);
    CHECK_EQ(cursors[1].opacity, 0);
    CHECK_EQ(cursors[2].opacity, 100);
}

TEST(swipesFollowTheirArrow) {
    Config config = Fixture::visible();
    config.timing.interval = {20, Unit::Milliseconds};
    Cursor& cursor = config.cursors.front();
    cursor.position = {0.5f, 0.75f};
    cursor.setMotion(Motion::Swipe);
    cursor.swipeTime = {30, Unit::Milliseconds};
    Fixture f(config);
    const SurfaceId start = kFirstCursorSurface + 1;
    const SurfaceId end = kFirstSwipeSurface + 1;
    CHECK(f.window(end) != nullptr);
    if (!f.window(end)) return;

    // Chaque bout se déplace seul, et la trajectoire passe sous les deux.
    CHECK(f.app->windows().front().surface == kPathSurface);
    CHECK(!f.app->windows().front().touchable);
    f.drag(end, {200, 900});
    CHECK(length(f.window(end)->bounds.center() - Point{200, 900}) < 3);
    CHECK(length(f.window(start)->bounds.center() - Point{540, 1800}) < 3);
    f.drag(start, {640, 1900});
    CHECK(length(f.window(end)->bounds.center() - Point{200, 900}) < 3);
    CHECK(f.saved().cursors.front().swipes());
    CHECK(length(f.saved().cursors.front().swipeTo() - Point{200.f / 1080, 900.f / 2400}) < 0.01f);

    f.tapPanel(kRun);
    std::this_thread::sleep_for(500ms);
    CHECK(f.window(end) != nullptr && !f.window(end)->touchable);
    f.tapPanel(kRun);
    const std::vector<Stroke> strokes = f.platform->strokes();
    CHECK(!strokes.empty());
    for (const Stroke& stroke : strokes) {
        CHECK(stroke.swipe.has_value());
        if (!stroke.swipe) continue;
        CHECK(length(stroke.at - Point{640, 1900}) < 3);
        CHECK(length(stroke.swipe->to - Point{200, 900}) < 3);
    }

    // En mode mini, ni curseur ni flèche.
    f.tapPanel(kLogo);
    CHECK(f.window(end) == nullptr);
    CHECK(f.window(kPathSurface) == nullptr);
}

TEST(trajectoriesDoNotHideAWatchedColor) {
    Config config = Fixture::visible();
    config.cursors.front().position = {0.5f, 0.75f};
    config.cursors.front().setMotion(Motion::Swipe);
    Cursor* watcher = config.addCursor({0.5f, 0.6f});  // En plein sur la trajectoire.
    watcher->watch = {ScreenRule::Is, 0x123456, 10, true, true};
    Fixture f(config);
    CHECK_EQ(f.window(kPathSurface)->opacity, 100);
    f.tapPanel(kRun);
    CHECK_EQ(f.window(kPathSurface)->opacity, 0);
    f.tapPanel(kRun);
    f.drag(kFirstCursorSurface + 2, {900, 1440});
    f.tapPanel(kRun);
    CHECK_EQ(f.window(kPathSurface)->opacity, 100);
}

TEST(directClicksNeverUseTheScreen) {
    Config config = Fixture::visible();
    config.cursors.front().method = ClickMethod::Direct;
    Fixture f(config);
    CHECK(!f.platform->nodeAccess);  // Rien n'est lu tant que les clics sont arrêtés.
    f.tapPanel(kRun);
    CHECK(f.platform->nodeAccess);
    std::this_thread::sleep_for(700ms);
    CHECK(f.platform->directClicks >= 3);
    CHECK(f.platform->strokes().empty());
    // Un doigt posé dans l'appli ne les arrête pas, même avec la pause activée.
    f.app->userTouched();
    const int before = f.platform->directClicks;
    std::this_thread::sleep_for(400ms);
    CHECK(f.platform->directClicks > before);
}

TEST(directClicksFallBackToTheFinger) {
    Config config = Fixture::visible();
    config.cursors.front().method = ClickMethod::Direct;
    Fixture f(config);
    f.platform->directResult = DirectResult::NothingThere;  // Un jeu : aucun bouton à lire.
    f.tapPanel(kRun);
    std::this_thread::sleep_for(900ms);
    CHECK(f.platform->directClicks >= 1 && f.platform->directClicks <= 2);
    CHECK(f.platform->strokes().size() >= 4);
}

TEST(nodesAreReadOnlyWhenNeeded) {
    Config config = Fixture::visible();
    config.addCursor({0.2f, 0.7f})->method = ClickMethod::Direct;
    Fixture f(config);
    f.tapPanel(kRun);
    CHECK(f.platform->nodeAccess);
    f.tapPanel(kRun);
    CHECK(!f.platform->nodeAccess);

    config.cursors[1].enabled = false;
    Fixture off(config);
    off.tapPanel(kRun);
    CHECK(!off.platform->nodeAccess);
}

TEST(touchingTheScreenPausesTheFinger) {
    Config config = Fixture::visible();
    config.pauseOnTouch = true;
    config.resumeAfter = {500, Unit::Milliseconds};
    Fixture f(config);
    f.tapPanel(kRun);
    std::this_thread::sleep_for(500ms);
    CHECK(!f.platform->strokes().empty());
    f.app->userTouched();
    std::this_thread::sleep_for(80ms);  // Un geste déjà parti peut finir.
    const auto paused = f.platform->strokes().size();
    std::this_thread::sleep_for(250ms);
    f.app->userTouched();  // Nouveau toucher : le délai repart.
    std::this_thread::sleep_for(350ms);
    CHECK_EQ(f.platform->strokes().size(), paused);
    CHECK(f.running());  // En pause, pas arrêté.
    std::this_thread::sleep_for(500ms);
    CHECK(f.platform->strokes().size() > paused);
}

TEST(updatesAreCheckedInUse) {
    Fixture f;
    CHECK_EQ(f.platform->updateChecks, 0);  // Le service seul ne se connecte à rien.
    f.app->homeOpened();
    f.app->homeOpened();
    CHECK_EQ(f.platform->updateChecks, 1);  // Rouvrir l'appli aussitôt ne redemande rien.
    f.tapPanel(kLogo);
    CHECK_EQ(f.platform->updateChecks, 1);
    Fixture panelOnly;
    panelOnly.tapPanel(kLogo);  // Sans jamais ouvrir l'écran principal.
    CHECK_EQ(panelOnly.platform->updateChecks, 1);

    Config config = Fixture::visible();
    config.checkUpdates = false;
    Fixture off(config);
    off.app->homeOpened();
    off.tapPanel(kLogo);
    CHECK_EQ(off.platform->updateChecks, 0);
}

TEST(updateInstallsOnceAndCanBeRetried) {
    const Release release{{0, 2, 0}, "- Nouveau", "https://exemple/helix.apk", 1000};
    Fixture f;
    f.app->releaseFound(release);
    f.redraw();
    CHECK(f.platform->installed.empty());  // Jamais sans que l'utilisateur le demande.

    const Metrics metrics{f.screen, kDensity, 1};
    const Point install = testing::update::announcement(metrics, f.saved(), release).action;
    f.tap(kHomeSurface, install);
    CHECK_EQ(f.platform->installed.size(), 1u);
    f.app->updateDownloaded(500);
    f.tap(kHomeSurface, install);
    f.app->updateInstalling();
    f.tap(kHomeSurface, install);
    CHECK_EQ(f.platform->installed.size(), 1u);  // Déjà en cours.

    f.app->updateStopped(true);
    f.tap(kHomeSurface, install);
    CHECK_EQ(f.platform->installed.size(), 2u);
}

TEST(newVersionOpensFromTheMenu) {
    const Release release{{0, 2, 0}, "- Nouveau", "https://exemple/helix.apk", 1000};
    Config config = Fixture::visible();
    config.dismissedUpdate = release.version;
    Fixture f(config);
    f.app->releaseFound(release);
    f.redraw();
    f.tapPanel(kRun);
    CHECK(f.running());
    f.press(kPanelSurface, kSettings * kDensity);
    f.press(kMenuSurface, f.menuRow(Fixture::Page::General, Text::NewVersion, 0, &release));
    CHECK_EQ(f.platform->homeOpenings, 1);
    CHECK(f.window(kMenuSurface) == nullptr);
    CHECK(!f.running());
    CHECK(f.saved().dismissedUpdate == Version{});  // L'annonce s'ouvre, même déjà refusée.
    CHECK(f.platform->installed.empty());
}

TEST(closedAnnouncementLeavesTheButton) {
    const Release release{{0, 2, 0}, "- Nouveau", "https://exemple/helix.apk", 1000};
    const Metrics metrics{kPhone, kDensity, 1};
    Fixture f;
    f.app->releaseFound(release);
    f.redraw();
    f.tap(kHomeSurface, testing::update::announcement(metrics, f.saved(), release).close);
    CHECK(f.saved().dismissedUpdate == release.version);
    CHECK(f.saved().overlayVisible);  // Le reste de la configuration ne bouge pas.
    CHECK(f.platform->installed.empty());

    // Refusée une fois, elle ne s'annonce plus, même après un redémarrage, mais s'installe encore.
    f.close();
    f.launch();
    f.app->releaseFound(release);
    f.redraw();
    f.tap(kHomeSurface, testing::update::line(metrics, f.saved(), release));
    CHECK_EQ(f.platform->installed.size(), 1u);
}

TEST(aScreenshotNeverShowsHelix) {
    Fixture f;
    f.tapPanel(kRun);
    f.tapPanel(kCapture);
    CHECK_EQ(f.platform->shots, 1);
    for (const WindowSpec& w : f.app->windows()) CHECK_EQ(w.opacity, 0);
    CHECK(f.running());  // Les clics attendent, sans s'arrêter.
    std::this_thread::sleep_for(120ms);
    const std::size_t before = f.platform->strokes().size();
    std::this_thread::sleep_for(300ms);
    CHECK_EQ(f.platform->strokes().size(), before);
    f.tapPanel(kCapture);  // Une seule à la fois.
    CHECK_EQ(f.platform->shots, 1);

    f.app->screenshotTaken();
    for (const WindowSpec& w : f.app->windows()) CHECK_EQ(w.opacity, 100);
    std::this_thread::sleep_for(300ms);
    CHECK(f.platform->strokes().size() > before);
    f.tapPanel(kCapture);  // L'image précédente n'est pas encore enregistrée.
    CHECK_EQ(f.platform->shots, 1);
    f.app->screenshotDone(true);
    f.tapPanel(kCapture);
    CHECK_EQ(f.platform->shots, 2);
    f.app->screenshotDone(false);  // Échec avant même l'image : Helix réapparaît aussi.
    for (const WindowSpec& w : f.app->windows()) CHECK_EQ(w.opacity, 100);
}

TEST(recordingTheScreen) {
    Config config = Fixture::visible();
    config.recording = {2, false, Sound::Microphone};
    Fixture f(config);
    f.tapPanel(kRun);
    f.tapPanel(kRecord);
    CHECK_EQ(f.platform->recordings.size(), 1u);
    CHECK(f.platform->recordings.front() == config.recording);

    // La question d'Android est à l'écran : Helix ne la cache pas, et ne prend aucun toucher.
    for (const WindowSpec& w : f.app->windows()) CHECK(w.opacity == 0 && !w.touchable);
    // Tant qu'Android demande son accord à l'utilisateur, aucun clic ne peut répondre à sa place.
    std::this_thread::sleep_for(120ms);
    const std::size_t before = f.platform->strokes().size();
    std::this_thread::sleep_for(300ms);
    CHECK_EQ(f.platform->strokes().size(), before);
    f.tapPanel(kRecord);
    CHECK_EQ(f.platform->recordings.size(), 1u);
    f.app->recordingStarted();
    CHECK(f.window(kPanelSurface)->opacity == 100 && f.window(kPanelSurface)->touchable);
    std::this_thread::sleep_for(300ms);
    CHECK(f.platform->strokes().size() > before);  // On peut filmer ses clics.

    f.tapPanel(kRecord);
    CHECK_EQ(f.platform->recordingStops, 1);
    f.tapPanel(kRecord);  // Le fichier se termine : rien d'autre ne démarre.
    CHECK_EQ(f.platform->recordings.size(), 1u);
    CHECK_EQ(f.platform->recordingStops, 1);
    f.app->recordingStopped(App::RecordingEnd::Saved);
    f.tapPanel(kRecord);
    CHECK_EQ(f.platform->recordings.size(), 2u);
    f.app->recordingStopped(App::RecordingEnd::Cancelled);  // Refusé.
    f.tapPanel(kRecord);
    CHECK_EQ(f.platform->recordings.size(), 3u);
}

TEST(everyPictureAndVideoIsAnnounced) {
    Config config = Fixture::visible();
    config.captureQuality = 80;
    Fixture f(config);
    const auto finish = [&] {
        for (int i = 0; i < 400 && f.window(kBannerSurface); ++i) {
            const Rect b = f.window(kBannerSurface)->bounds;
            f.paint(kBannerSurface, {b.w, b.h});
            std::this_thread::sleep_for(8ms);
        }
        CHECK(f.window(kBannerSurface) == nullptr);
    };
    CHECK(f.window(kBannerSurface) == nullptr);
    f.tapPanel(kCapture);
    CHECK_EQ(f.platform->shotQuality, 80);
    f.app->screenshotTaken();
    CHECK(f.window(kBannerSurface) == nullptr);  // Pas avant que l'image soit enregistrée.
    f.app->screenshotDone(true);
    const WindowSpec* banner = f.window(kBannerSurface);
    CHECK(banner != nullptr && !banner->touchable && banner->opacity == 100);
    CHECK(banner->bounds.y < 60 * kDensity);
    f.tapPanel(kCapture);  // La suivante ne montre pas la notif de la précédente.
    CHECK_EQ(f.window(kBannerSurface)->opacity, 0);
    f.app->screenshotDone(false);
    finish();

    f.tapPanel(kRecord);
    f.app->recordingStopped(App::RecordingEnd::Cancelled);
    CHECK(f.window(kBannerSurface) == nullptr);  // Refusée : l'utilisateur le sait déjà.
    f.tapPanel(kRecord);
    f.app->recordingStarted();
    f.redraw();
    f.tapPanel(kHide + kFilming);  // Masquer enregistre, et le dit encore.
    CHECK(f.window(kPanelSurface) == nullptr);
    f.app->recordingStopped(App::RecordingEnd::Saved);
    CHECK(f.window(kBannerSurface) != nullptr);
    f.app->setServiceConnected(false);
    f.app->setServiceConnected(true);
    CHECK(f.window(kBannerSurface) == nullptr);
}

TEST(theBannerNeverHidesAWatchedColor) {
    Config config = Fixture::visible();
    config.cursors.front().position = {0.5f, 60 * kDensity / kPhone.h};
    config.cursors.front().watch = {ScreenRule::Is, 0x112233, 10, true, true};
    Fixture f(config);
    f.tapPanel(kCapture);
    f.app->screenshotDone(true);
    CHECK_EQ(f.window(kBannerSurface)->opacity, 100);
    f.tapPanel(kRun);
    CHECK_EQ(f.window(kBannerSurface)->opacity, 0);
}

TEST(pausingAVideo) {
    Fixture f;
    f.tapPanel(kRecord);
    f.app->recordingStarted();
    f.redraw();
    const float tall = f.window(kPanelSurface)->bounds.h;
    f.tapPanel(kPause);
    f.tapPanel(kPause);
    f.tapPanel(kPause);
    CHECK(f.platform->pauses == (std::vector<bool>{true, false, true}));
    f.tapPanel(kRecord);  // Arrêtée depuis la pause.
    CHECK_EQ(f.platform->recordingStops, 1);
    f.redraw();
    CHECK(f.window(kPanelSurface)->bounds.h < tall);  // Son bouton est parti avec elle.
    f.app->recordingStopped(App::RecordingEnd::Saved);
    f.redraw();
    f.tapPanel(kSettings);
    CHECK(f.window(kMenuSurface) != nullptr);
    CHECK_EQ(f.platform->pauses.size(), 3u);
}

TEST(nothingRecordsWithoutThePanel) {
    Fixture f;
    f.tapPanel(kRecord);
    f.app->recordingStarted();
    f.redraw();
    f.tapPanel(kHide + kFilming);
    CHECK_EQ(f.platform->recordingStops, 1);
    f.app->recordingStopped(App::RecordingEnd::Saved);

    // Masqué pendant la demande d'Android : la vidéo s'arrête aussitôt commencée.
    f.tapShowPanel();
    f.tapPanel(kRecord);
    f.tapPanel(kHide);
    CHECK_EQ(f.platform->recordingStops, 1);
    f.app->recordingStarted();
    CHECK_EQ(f.platform->recordingStops, 2);
    f.app->recordingStopped(App::RecordingEnd::Saved);

    // Service coupé.
    f.tapShowPanel();
    f.tapPanel(kRecord);
    f.app->recordingStarted();
    f.app->setServiceConnected(false);
    CHECK_EQ(f.platform->recordingStops, 3);
}

TEST(aCursorThatFollowsAPicture) {
    Fixture f;
    // Un écran sombre, et un bouton rayé à un endroit donné.
    std::vector<std::uint32_t> pixels;
    const auto screenWith = [&](int left, int top) {
        const ScreenImage image = solid(pixels, f.screen, 0x202428);
        for (int y = 0; y < 120; ++y) {
            for (int x = 0; x < 300; ++x) {
                const bool stripe = (x / 20 + y / 30) % 2 == 0;
                pixels[static_cast<std::size_t>(top + y) * static_cast<std::size_t>(image.width) +
                       static_cast<std::size_t>(left + x)] = stripe ? 0xFF30C0F0u : 0xFFF0F0F0u;
            }
        }
        return image;
    };
    const auto answer = [&](int left, int top) {
        const ScreenImage image = screenWith(left, top);
        f.app->pickCaptured(&image);
    };

    f.openClicker();
    const auto surfaces = [&] {
        std::vector<SurfaceId> all;
        for (const WindowSpec& w : f.app->windows()) all.push_back(w.surface);
        return all;
    };
    const auto before = surfaces();
    f.press(kMenuSurface, f.menuRow(Fixture::Page::Clicker, Text::AddImage));
    CHECK_EQ(f.platform->picks, 1);
    // Une fenêtre de plus ferait reposer le menu, et l'ancien resterait sur la capture.
    CHECK(surfaces() == before);
    for (const WindowSpec& w : f.app->windows()) CHECK_EQ(w.opacity, 0);
    answer(400, 900);
    CHECK(f.window(kPickerSurface) != nullptr);
    f.paint(kPickerSurface, f.screen);
    const Point confirm{780, f.screen.h - (48 + 14 + 23) * kDensity};
    // On l'entoure, on valide.
    for (const auto& [action, at] : {std::pair{TouchAction::Down, Point{400, 900}},
                                     std::pair{TouchAction::Move, Point{600, 960}},
                                     std::pair{TouchAction::Move, Point{700, 1020}},
                                     std::pair{TouchAction::Up, Point{700, 1020}},
                                     std::pair{TouchAction::Down, confirm},
                                     std::pair{TouchAction::Up, confirm}}) {
        f.touch(kPickerSurface, action, at);
    }
    CHECK(f.window(kPickerSurface) == nullptr);
    const Config saved = f.saved();
    CHECK_EQ(saved.cursors.size(), 2u);
    const Cursor& added = saved.cursors.back();
    CHECK(added.watch.clicksOnTarget() && added.watch.image == 1);
    CHECK(length(onScreen(added, f.screen) - Point{550, 960}) < 2);
    CHECK(loadPicture(f.path + ".image1").has_value());

    // En marche, elle a bougé : le clic la suit, et aucun curseur ne la couvre.
    f.press(kMenuSurface, {5, 5});
    f.redraw();
    f.tapPanel(kRun);
    CHECK(f.platform->watching);
    for (const WindowSpec& w : f.cursorWindows()) CHECK_EQ(w.opacity, 0);
    std::this_thread::sleep_for(700ms);
    const auto clicksAt = [&](Point wanted) {
        int count = 0;
        for (const Stroke& s : f.platform->strokes()) count += length(s.at - wanted) < 2 ? 1 : 0;
        return count;
    };
    f.app->watchCaptured(screenWith(120, 1500), std::chrono::steady_clock::now());
    std::this_thread::sleep_for(250ms);
    CHECK_EQ(clicksAt({270, 1560}), 1);
    f.app->watchCaptured(solid(pixels, f.screen, 0x202428), std::chrono::steady_clock::now());
    std::this_thread::sleep_for(250ms);
    CHECK_EQ(clicksAt({270, 1560}), 1);
    f.app->stopClicking();

    // Supprimer le curseur supprime son image.
    f.redraw();
    f.close();
    Config without = f.saved();
    without.removeCursor(added.id);
    CHECK(saveConfig(without, f.path));
    f.launch();
    CHECK(!loadPicture(f.path + ".image1").has_value());
}

TEST(aCursorThatFollowsAText) {
    Fixture f;
    std::vector<std::uint32_t> pixels;
    const ScreenImage image = solid(pixels, f.screen, 0x202428);
    const Point confirm{780, f.screen.h - (48 + 14 + 23) * kDensity};
    const auto add = [&](const Words& words, Point at) {
        f.openClicker();
        f.press(kMenuSurface, f.menuRow(Fixture::Page::Clicker, Text::AddText));
        CHECK(f.platform->textAsked);
        for (const WindowSpec& w : f.app->windows()) CHECK_EQ(w.opacity, 0);
        f.app->pickCaptured(&image);
        CHECK(f.window(kPickerSurface) != nullptr);  // L'écran figé s'affiche avant la fin de la lecture.
        f.paint(kPickerSurface, f.screen);
        f.app->pickRead(&words);
        f.press(kPickerSurface, at);
        f.press(kPickerSurface, confirm);
        CHECK(f.window(kPickerSurface) == nullptr);
    };
    add({{"Récupérer", {400, 900, 300, 60}, 0}}, {500, 930});
    Config saved = f.saved();
    CHECK_EQ(saved.cursors.size(), 2u);
    const ScreenCondition text = saved.cursors.back().watch;
    CHECK(text.clicksOnTarget() && text.text == "Récupérer" && !text.readsNumber);
    CHECK(length(onScreen(saved.cursors.back(), f.screen) - Point{550, 930}) < 2);

    // Un nombre seul : le clic reste sous le curseur, qui n'est pas posé dessus.
    f.press(kMenuSurface, {5, 5});
    add({{"1", {700, 200, 20, 40}, 0}, {"250", {730, 200, 60, 40}, 0}}, {740, 220});
    saved = f.saved();
    CHECK_EQ(saved.cursors.size(), 3u);
    const ScreenCondition number = saved.cursors.back().watch;
    CHECK(number.readsNumber && number.limit == 1250 && !number.clicksOnTarget());
    const Point under = onScreen(saved.cursors.back(), f.screen);
    CHECK(length(under - Point{740, 220}) > 300);
    CHECK(length(under - onScreen(saved.cursors.front(), f.screen)) > 60);  // Ni sur un autre curseur.

    // En marche.
    f.press(kMenuSurface, {5, 5});
    f.redraw();
    f.tapPanel(kRun);
    CHECK(f.platform->watching);
    for (const WindowSpec& w : f.cursorWindows()) CHECK_EQ(w.opacity, 0);
    CHECK(f.app->textArea(f.screen) == (Rect{0, 0, f.screen.w, f.screen.h}));
    std::this_thread::sleep_for(700ms);
    const auto clicksAt = [&](Point wanted) {
        int count = 0;
        for (const Stroke& s : f.platform->strokes()) count += length(s.at - wanted) < 2 ? 1 : 0;
        return count;
    };
    f.app->textRead({{"RECUPERER", {100, 1500, 300, 60}, 0}, {"999", {720, 200, 60, 40}, 1}}, f.screen,
                    std::chrono::steady_clock::now());
    std::this_thread::sleep_for(250ms);
    CHECK_EQ(clicksAt({250, 1530}), 1);
    CHECK_EQ(clicksAt(under), 0);
    f.app->textRead({{"2.5K", {720, 200, 80, 40}, 0}}, f.screen, std::chrono::steady_clock::now());
    std::this_thread::sleep_for(250ms);
    CHECK_EQ(clicksAt({250, 1530}), 1);
    CHECK_EQ(clicksAt(under), 1);
    f.app->stopClicking();
}

TEST(aScenarioFromTheMenuToTheClicks) {
    Fixture f;
    std::vector<std::uint32_t> pixels;
    const ScreenImage image = solid(pixels, f.screen, 0x202428);
    const Point confirm{780, f.screen.h - (48 + 14 + 23) * kDensity};
    const Words words{{"Récupérer", {400, 900, 300, 60}, 0}};
    f.openClicker();
    f.press(kMenuSurface, f.menuRow(Fixture::Page::Clicker, Text::AddScenario));
    CHECK(f.saved().scenarios.size() == 1 && f.saved().onlyScenarios);

    // Si « Récupérer » est à l'écran…
    f.tapScenario(Text::AddCondition, 0);
    CHECK(f.platform->textAsked);
    f.app->pickCaptured(&image);
    f.paint(kPickerSurface, f.screen);
    f.app->pickRead(&words);
    f.press(kPickerSurface, {500, 930});
    f.press(kPickerSurface, confirm);
    Config saved = f.saved();
    CHECK(saved.cursors.size() == 1 && saved.scenarios[0].conditions.size() == 1);
    CHECK_EQ(saved.scenarios[0].conditions[0].text, "Récupérer");
    CHECK(f.window(kMenuSurface) != nullptr);

    // … cliquer dessus, puis à un endroit montré du doigt, me prévenir, et prendre une capture.
    f.tapScenario(Text::AddStep, 0);
    f.tapScenario(Text::AddStep, 1);
    f.app->pickCaptured(&image);
    f.paint(kPickerSurface, f.screen);
    f.press(kPickerSurface, {300, 700});
    f.press(kPickerSurface, confirm);
    f.tapScenario(Text::AddStep, 7);
    f.tapScenario(Text::AddStep, 6);
    saved = f.saved();
    const std::vector<Step>& steps = saved.scenarios[0].steps;
    CHECK_EQ(steps.size(), 4u);
    if (steps.size() != 4) return;
    CHECK(steps[0].kind == StepKind::ClickTarget && steps[1].kind == StepKind::Cursor);
    CHECK(steps[2].kind == StepKind::Notify && steps[3].kind == StepKind::Screenshot);
    CHECK_EQ(saved.cursors.size(), 2u);
    CHECK(saved.cursors[1].trigger == Trigger::Scenario && !saved.cursors[1].watch.active());
    const Point place = onScreen(saved.cursors[1], f.screen);
    CHECK(length(place - Point{300, 700}) < 2);

    // « Tester maintenant » lit l'écran, et répond.
    f.tapScenario(Text::TestWatch);
    CHECK(f.platform->textAsked);
    f.app->pickCaptured(&image);
    f.app->pickRead(&words);
    CHECK(f.window(kBannerSurface) != nullptr);

    // En marche : seul le scénario clique, le curseur de départ se tait.
    f.press(kMenuSurface, {5, 5});
    f.redraw();
    f.tapPanel(kRun);
    CHECK(f.platform->watching);
    std::this_thread::sleep_for(700ms);
    CHECK(f.platform->strokes().empty());
    f.app->textRead(words, f.screen, std::chrono::steady_clock::now());
    std::this_thread::sleep_for(400ms);
    const std::vector<Stroke> strokes = f.platform->strokes();
    CHECK_EQ(strokes.size(), 2u);
    if (strokes.size() != 2) return;
    CHECK(length(strokes[0].at - Point{550, 930}) < 2 && length(strokes[1].at - place) < 2);
    CHECK_EQ(f.platform->callBacks.load(), 2);
    CHECK_EQ(f.platform->shots, 0);  // Demandée par le thread du moteur, faite sur le principal.
    f.app->called();
    CHECK_EQ(f.platform->shots, 1);
    f.app->called();  // Rien de plus.
    CHECK_EQ(f.platform->shots, 1);
    f.app->screenshotTaken();
    f.app->screenshotDone(true);
    f.app->stopClicking();
}

TEST(aTextReadTooLateIsIgnored) {
    Fixture f;
    std::vector<std::uint32_t> pixels;
    const ScreenImage image = solid(pixels, f.screen, 0x202428);
    const Words words{{"Acheter", {400, 900, 300, 60}, 0}};
    f.app->pickRead(&words);  // Personne n'attend rien.
    f.openClicker();
    f.press(kMenuSurface, f.menuRow(Fixture::Page::Clicker, Text::AddText));
    f.app->pickRead(&words);  // Celui d'une demande abandonnée.
    f.app->pickCaptured(&image);
    f.paint(kPickerSurface, f.screen);
    f.press(kPickerSurface, {300, f.screen.h - (48 + 14 + 23) * kDensity});  // Annulé pendant la lecture.
    CHECK(f.window(kPickerSurface) == nullptr);
    f.app->pickRead(&words);
    f.app->pickRead(nullptr);
    CHECK(f.window(kPickerSurface) == nullptr);
    CHECK_EQ(f.saved().cursors.size(), 1u);

    // Capture ratée, puis lecture ratée : le menu revient, ou la vue dit qu'il n'y a rien.
    f.press(kMenuSurface, f.menuRow(Fixture::Page::Clicker, Text::AddText));
    f.app->pickCaptured(nullptr);
    CHECK(f.window(kPickerSurface) == nullptr);
    f.press(kMenuSurface, f.menuRow(Fixture::Page::Clicker, Text::AddText));
    f.app->pickCaptured(&image);
    f.app->pickRead(nullptr);
    f.paint(kPickerSurface, f.screen);
    CHECK(f.window(kPickerSurface) != nullptr);
}

TEST(givingUpAPictureLeavesNothing) {
    Fixture f;
    std::vector<std::uint32_t> pixels;
    const ScreenImage image = solid(pixels, f.screen, 0x202428);
    const auto add = [&] {
        f.openClicker();
        f.press(kMenuSurface, f.menuRow(Fixture::Page::Clicker, Text::AddImage));
    };
    add();
    f.app->pickCaptured(&image);
    f.paint(kPickerSurface, f.screen);
    const Point cancel{300, f.screen.h - (48 + 14 + 23) * kDensity};
    f.press(kPickerSurface, cancel);
    CHECK(f.window(kPickerSurface) == nullptr);
    CHECK_EQ(f.saved().cursors.size(), 1u);
    add();
    f.app->pickCaptured(nullptr);  // Capture ratée.
    CHECK(f.window(kPickerSurface) == nullptr);
    CHECK_EQ(f.saved().cursors.size(), 1u);
}

TEST(anUpdateNeverCutsARecording) {
    const Release release{{9, 0, 0}, "- Nouveau", "https://exemple/helix.apk", 100};
    const Metrics metrics{kPhone, kDensity, 1};
    Fixture f;
    f.app->releaseFound(release);
    f.redraw();
    f.tapPanel(kRecord);
    f.app->recordingStarted();
    f.tap(kHomeSurface, testing::update::announcement(metrics, f.saved(), release).action);
    CHECK_EQ(f.platform->recordingStops, 1);
    CHECK(f.platform->installed.empty());  // La vidéo d'abord.
    f.app->recordingStopped(App::RecordingEnd::Saved);
    CHECK_EQ(f.platform->installed.size(), 1u);
    f.tapPanel(kRecord);  // Pendant le téléchargement, rien ne commence.
    CHECK_EQ(f.platform->recordings.size(), 1u);
}

TEST(removingAToolStopsIt) {
    Fixture f;
    f.tapPanel(kRun);
    CHECK(f.running());
    f.openClicker();
    f.press(kMenuSurface, f.menuRow(Fixture::Page::Clicker, Text::UseTool));
    f.press(kMenuSurface, {5, 5});
    CHECK(!f.saved().tools.clicker);
    CHECK(f.cursorWindows().empty());
    std::this_thread::sleep_for(120ms);
    const std::size_t before = f.platform->strokes().size();
    std::this_thread::sleep_for(250ms);
    CHECK_EQ(f.platform->strokes().size(), before);
    CHECK(f.window(kPanelSurface)->bounds.h < 260 * kDensity);
}

TEST(lookingForAnUpdateByHand) {
    Config config = Fixture::visible();
    config.checkUpdates = false;  // Même coupée, la recherche obéit quand on la demande.
    Fixture f(config);
    const auto search = [&] {
        f.press(kPanelSurface, kSettings * kDensity);
        f.press(kMenuSurface, f.menuRow(Fixture::Page::General, Text::SearchUpdate));
    };
    search();
    CHECK_EQ(f.platform->updateChecks, 1);
    f.app->updateSearchFailed();
    search();  // Tout de suite après un échec, ou une réponse.
    CHECK_EQ(f.platform->updateChecks, 2);
    f.app->releaseFound({{0, 1, 0}, "", "https://exemple/helix.apk", 100});
    search();
    CHECK_EQ(f.platform->updateChecks, 3);
    const Release release{{9, 0, 0}, "- Nouveau", "https://exemple/helix.apk", 100};
    f.app->releaseFound(release);
    f.press(kPanelSurface, kSettings * kDensity);
    f.press(kMenuSurface, f.menuRow(Fixture::Page::General, Text::NewVersion, 0, &release));
    CHECK_EQ(f.platform->homeOpenings, 1);
}

TEST(eachAppLoadsItsOwnConfig) {
    const AppInfo game{"com.jeu", "Mon jeu"};
    const AppInfo other{"com.autre", "Autre"};
    const auto cursorAt = [](Fixture& f) { return f.cursorWindows().front().bounds.center(); };
    Fixture f;
    CHECK(!f.platform->watchingApps);  // Rien à charger : Helix n'écoute rien.
    CHECK_EQ(f.platform->appQuestions, 0);

    // Dans le jeu, l'interrupteur du menu lui donne une copie de la config du moment.
    f.app->appInFront(game);
    f.openClicker();
    CHECK_EQ(f.platform->appQuestions, 1);
    f.press(kMenuSurface, f.menuRow(Fixture::Page::Clicker, Text::Configuration));
    f.press(kMenuSurface, f.profilesRow(f.strings()(Text::OwnConfig, game.label), game));
    f.press(kMenuSurface, {5, 5});
    f.redraw();
    CHECK(f.platform->watchingApps);
    CHECK(f.saved().activeProfile != f.saved().generalProfile);

    const Point general = cursorAt(f);
    const SurfaceId cursor = kFirstCursorSurface + 1;
    f.drag(cursor, {200, 1800});
    f.tapPanel(kRun);
    CHECK(f.running());

    // Ailleurs, la générale revient, et les clics s'arrêtent.
    f.app->appInFront(other);
    f.redraw();
    CHECK(!f.running());
    CHECK(length(cursorAt(f) - general) < 3);
    f.tapPanel(kRun);
    f.app->appInFront({});  // Entre deux applis sans config, rien ne change.
    CHECK(f.running());
    f.tapPanel(kRun);

    f.app->appInFront(game);
    f.redraw();
    CHECK(length(cursorAt(f) - Point{200, 1800}) < 3);

    // Au redémarrage, Helix ne sait pas encore où il est : la générale, puis la bonne.
    f.close();
    f.launch();
    CHECK(f.platform->watchingApps);
    CHECK_EQ(f.platform->appQuestions, 1);
    CHECK(length(cursorAt(f) - general) < 3);
    f.app->appInFront(game);
    f.redraw();
    CHECK(length(cursorAt(f) - Point{200, 1800}) < 3);

    // Sans plus aucune config d'appli, il n'écoute plus.
    f.openClicker();
    f.press(kMenuSurface, f.menuRow(Fixture::Page::Clicker, Text::Configuration));
    f.press(kMenuSurface, f.profilesRow(f.strings()(Text::OwnConfig, game.label), game));
    CHECK(!f.platform->watchingApps);
    CHECK(length(cursorAt(f) - general) < 3);
}

TEST(theScreenStaysOnOnlyWithThePanel) {
    Config config = Fixture::visible();
    Fixture off(config);
    CHECK(!off.window(kPanelSurface)->keepsAwake);
    config.keepAwake = true;
    Fixture f(config);
    CHECK(f.window(kPanelSurface)->keepsAwake);
    f.tapPanel(kLogo);
    CHECK(f.window(kPanelSurface)->keepsAwake);  // En mode mini aussi.
    for (const WindowSpec& w : f.app->windows()) CHECK_EQ(w.keepsAwake, w.surface == kPanelSurface);
}

TEST(losingTheServiceStops) {
    Fixture f;
    f.tapPanel(kRun);
    std::this_thread::sleep_for(400ms);
    f.app->setServiceConnected(false);
    CHECK(f.app->windows().empty());
    std::this_thread::sleep_for(100ms);
    const auto count = f.platform->strokes().size();
    CHECK(count > 0);
    std::this_thread::sleep_for(250ms);
    CHECK_EQ(f.platform->strokes().size(), count);
}

TEST(freeSpotAvoidsEverything) {
    const Size screen{1080, 2400};
    const Rect panel{400, 900, 300, 500};
    std::vector<Point> taken;
    for (int i = 0; i < 25; ++i) {
        const Point p = freeSpot(screen, 190, taken, panel);
        CHECK(!panel.contains(p));
        for (const Point other : taken) CHECK(length(p - other) > 150);
        taken.push_back(p);
    }
}

HELIX_TEST_MAIN()
