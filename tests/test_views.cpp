// Les vues hors menu : curseurs flottants, panneau et écran principal, avec un faux contrôleur.

#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "support/check.h"
#include "support/fakes.h"
#include "ui/cursor_view.h"
#include "ui/home_view.h"
#include "ui/banner_view.h"
#include "ui/crop_view.h"
#include "ui/text_pick_view.h"
#include "ui/panel_view.h"
#include "ui/picker_view.h"
#include "ui/theme.h"
#include "ui/trajectory.h"

using namespace helix;
using namespace helix::testing::panel;

namespace {

constexpr float kFrame = 1.f / 60;

// Note tout ce que les vues demandent, sans rien faire : une demande de trop se voit aussi.
struct Recorder final : Actions {
    std::vector<std::string> calls;
    Point moved{};
    Piece piece{};
    Point aimed{};
    ImagePick pick{};
    Config applied;
    Tools tools;  // Ceux de la vue : ce qui en diffère a été basculé.

    static const char* name(Tool tool) {
        return tool == Tool::Clicker ? "clicker" : tool == Tool::Capture ? "capture" : "recorder";
    }

    void installUpdate() override { calls.push_back("install"); }
    void dismissUpdate() override { calls.push_back("dismiss"); }
    void showUpdate() override { calls.push_back("showUpdate"); }
    void searchUpdate() override { calls.push_back("searchUpdate"); }
    void addGeneralConfig() override { calls.push_back("addConfig"); }
    void removeConfig(int id) override { calls.push_back("removeConfig " + std::to_string(id)); }
    void toggleOverlay() override { calls.push_back("overlay"); }
    void toggleRunning() override { calls.push_back("run"); }
    void toggleCompact() override { calls.push_back("compact"); }
    void openServiceSettings() override { calls.push_back("authorize"); }
    void openAppInfo() override { calls.push_back("appInfo"); }
    void movePanel(Point p) override { calls.push_back("movePanel"), moved = p; }
    void dropPanel() override { calls.push_back("dropPanel"); }
    void addCursor() override { calls.push_back("add"); }
    void removeCursor(int id) override { calls.push_back("remove " + std::to_string(id)); }
    void moveCursor(int id, Point p) override {
        calls.push_back("move " + std::to_string(id)), moved = p;
    }
    void moveSwipeEnd(int id, Point p) override {
        calls.push_back("moveEnd " + std::to_string(id)), moved = p;
    }
    void dropCursor(int id) override { calls.push_back("drop " + std::to_string(id)); }
    void takeColorUnder(int id) override { calls.push_back("take " + std::to_string(id)); }
    void openColorPicker(ConditionRef ref) override { calls.push_back("pick " + std::to_string(ref.cursor)); }
    void choosePlace(int scenario) override { calls.push_back("place " + std::to_string(scenario)); }
    void closeColorPicker(std::optional<ColorPick> pick) override {
        calls.push_back(pick ? "couleur " + std::to_string(pick->rgb) : "annuler");
        if (pick) aimed = pick->at;
    }
    void takeScreenshot() override { calls.push_back("capture"); }
    void toggleRecording() override { calls.push_back("record"); }
    void togglePause() override { calls.push_back("pause"); }
    void chooseImage(ConditionRef ref) override { calls.push_back("chooseImage " + std::to_string(ref.cursor)); }
    void closeImagePicker(std::optional<ImagePick> p) override {
        calls.push_back(p ? "image" : "annuler");
        if (p) pick = *p;
    }
    void chooseText(ConditionRef ref) override { calls.push_back("chooseText " + std::to_string(ref.cursor)); }
    void closeTextPicker(std::optional<Piece> pick) override {
        calls.push_back(pick ? "lu " + pick->text : "annuler");
        if (pick) piece = *pick;
    }
    void testWatch(ConditionRef ref) override { calls.push_back("testWatch " + std::to_string(ref.cursor)); }
    void testScenario(int id) override { calls.push_back("testScenario " + std::to_string(id)); }
    void openMenu() override { calls.push_back("menu"); }
    void openToolMenu(Tool tool) override { calls.push_back(std::string("réglages ") + name(tool)); }
    void openCursorMenu(int id) override { calls.push_back("cursorMenu " + std::to_string(id)); }
    void closeMenu() override { calls.push_back("closeMenu"); }
    void applyConfig(const Config& config, bool final) override {
        const char* what = nullptr;
        for (const Tool tool : kTools) {
            if (config.tools.uses(tool) != tools.uses(tool)) what = name(tool);
        }
        calls.push_back(what ? what
                             : std::string(final ? "apply" : "preview") +
                                   (config.language == Language::French ? " fr" : " en"));
        applied = config;
    }

    // Les appels depuis la dernière fois, séparés par des virgules.
    std::string take() {
        std::string all;
        for (const std::string& call : calls) all += (all.empty() ? "" : ", ") + call;
        calls.clear();
        return all;
    }
};

struct Image {
    int w, h;
    std::vector<std::uint32_t> pixels;

    explicit Image(Size size)
        : w(static_cast<int>(size.w)), h(static_cast<int>(size.h)),
          pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(h)) {}
    Canvas canvas() { return {pixels.data(), w, h, static_cast<std::size_t>(w) * 4}; }
    std::uint32_t at(int x, int y) const {
        return pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                      static_cast<std::size_t>(x)];
    }
    std::uint32_t center() const { return at(w / 2, h / 2); }
    int painted() const {
        return static_cast<int>(
            std::count_if(pixels.begin(), pixels.end(), [](std::uint32_t p) { return p != 0; }));
    }
};

std::uint32_t opaque(std::uint32_t rgb) {
    return 0xFF000000u | (rgb & 0xFF) << 16 | (rgb & 0xFF00) | rgb >> 16;
}

Config withCursors(int count) {
    Config config;
    while (static_cast<int>(config.cursors.size()) < count) config.addCursor({0.5f, 0.5f});
    return config;
}

// Un curseur flottant posé sur l'écran, comme App le ferait vivre.
struct CursorFixture {
    Config config;
    bool running = false;
    bool animate = true;
    float density = 3;
    Point center{500, 800};
    Recorder actions;
    TextEngine text{std::make_unique<testing::BlockText>()};
    CursorView view;

    explicit CursorFixture(int cursors = 1, int id = 1,
                           CursorView::Part part = CursorView::Part::Start)
        : config(withCursors(cursors)), view(id, part, text, actions) {}

    Metrics metrics() const {
        return {CursorView::windowSize(density, config.cursorSize), density, 1};
    }
    bool draw(Image& image, float dt = kFrame) {
        const Strings strings(config.language);
        Canvas canvas = image.canvas();
        return view.draw(canvas, metrics(), {true, running, animate, true, config, strings}, dt);
    }
    bool draw(float dt = kFrame) {
        Image image(metrics().size);
        return draw(image, dt);
    }
    // L'image une fois les animations terminées.
    Image settled() {
        Image image(metrics().size);
        for (int i = 0; i < 120; ++i) draw(image);
        return image;
    }
    void touch(TouchAction action, Point screen) {
        view.touch({action, screen - center + Point{metrics().size.w / 2, metrics().size.h / 2},
                    screen},
                   metrics(), center);
    }
};

struct PanelFixture {
    Config config;
    bool running = false;
    bool animate = false;
    Recorder actions;
    TextEngine text{std::make_unique<testing::BlockText>()};
    PanelView view{text, actions};
    RecorderState recorder;
    float u = 3;
    UpdateFlow update{Version{0, 0, 1}};

    bool draw(Image& image, float dt = kFrame) {
        const Strings strings(config.language);
        Canvas canvas = image.canvas();
        return view.draw(canvas, {{static_cast<float>(image.w), static_cast<float>(image.h)}, 3, 1},
                         {true, running, animate, true, config, strings, &update, true, false,
                          nullptr, true, recorder},
                         dt, u);
    }
    Image drawn() {
        Image image(PanelView::windowSize(u, config, recorder.filming(), view.collapsed(config)));
        draw(image);
        return image;
    }
    void touch(TouchAction action, Point dp, Point screenShift = {}) {
        const Strings strings(config.language);
        const Point local = dp * u;
        view.touch({action, local, local + screenShift},
                   {PanelView::windowSize(u, config, recorder.filming(), false), 3, 1},
                   {true, running, animate, true, config, strings, nullptr, true, false, nullptr,
                    true, recorder},
                   {100, 200}, u);
    }
    std::string tap(Point dp) {
        touch(TouchAction::Down, dp);
        touch(TouchAction::Up, dp);
        return actions.take();
    }
};

struct Screen {
    Size size;
    float density;
    float fontScale;
    Insets insets;
};

const Screen kScreens[] = {
    {{1080, 2340}, 2.625f, 1, {0, 84, 0, 63}},      // Téléphone
    {{1080, 2340}, 2.625f, 1.5f, {0, 84, 0, 63}},   // Grande police
    {{2340, 1080}, 2.625f, 1, {84, 60, 0, 63}},     // Paysage
    {{480, 800}, 1.5f, 1.3f, {0, 36, 0, 0}},        // Petit téléphone
    {{1080, 800}, 2.625f, 1, {0, 0, 0, 63}},        // Écran partagé en deux
    {{540, 1200}, 2.625f, 1, {0, 0, 0, 0}},         // Partagé dans la largeur
    {{2560, 1600}, 2, 1, {0, 48, 0, 48}},           // Tablette
};

struct HomeFixture {
    Config config;
    Screen screen;
    bool service = true;
    bool mayBlock = false;
    bool recentAndroid = true;  // Sait capturer et filmer l'écran.
    bool running = false;
    bool animate = false;
    std::optional<UpdateFlow> update;  // Vide : l'appli n'en parle pas.
    Recorder actions;
    TextEngine text{std::make_unique<testing::BlockText>()};
    HomeView view{text, actions};

    HomeFixture(const Screen& s, Language language) : screen(s) {
        config.language = language;
        view.setInsets(s.insets);
    }
    Metrics metrics() const { return {screen.size, screen.density, screen.fontScale}; }
    UiState state(const Strings& strings) const {
        return {service, running,  animate, recentAndroid, config,
                strings, update ? &*update : nullptr,
                true,    mayBlock, nullptr, recentAndroid};
    }
    bool draw(Image& image) {
        const Strings strings(config.language);
        Canvas canvas = image.canvas();
        return view.draw(canvas, metrics(), state(strings), kFrame);
    }
    Image drawn() {
        Image image(screen.size);
        draw(image);
        return image;
    }
    void touch(TouchAction action, Point p) {
        const Strings strings(config.language);
        view.touch({action, p, p}, metrics(), state(strings));
    }
    std::string tap(Point p) {
        touch(TouchAction::Down, p);
        touch(TouchAction::Up, p);
        return actions.take();
    }
    // Une version 0.3.0 sur GitHub, pour une appli en 0.2.0.
    UpdateFlow& offer(const std::string& notes = "### Nouveau\n- Une chose",
                      std::int64_t size = 1000) {
        update.emplace(Version{0, 2, 0});
        update->found({Version{0, 3, 0}, notes, "https://exemple/helix.apk", size});
        return *update;
    }
    // Ce que fait l'appli quand on ferme l'annonce.
    void dismissed() { config.dismissedUpdate = Version{0, 3, 0}; }
    // Appuie partout, tous les `probe` dp, et rend la zone de chaque action : la mise en page
    // reste libre d'évoluer.
    std::map<std::string, Rect> zones(float probe = 8) {
        const float step = probe * screen.density;
        std::map<std::string, Rect> found;
        for (float y = 1; y < screen.size.h; y += step) {
            for (float x = 1; x < screen.size.w; x += step) {
                const std::string action = tap({x, y});
                if (action.empty()) continue;
                Rect& r = found.try_emplace(action, Rect{x, y, 0, 0}).first->second;
                const float right = std::max(r.right(), x + step);
                const float bottom = std::max(r.bottom(), y + step);
                r.x = std::min(r.x, x), r.y = std::min(r.y, y);
                r.w = right - r.x, r.h = bottom - r.y;
            }
        }
        return found;
    }
};

// Ce que demande le choix de l'autre langue.
const char* other(Language language) {
    return language == Language::French ? "apply en" : "apply fr";
}

}  // namespace

// --- Curseurs --------------------------------------------------------------------------------

TEST(cursorWindowKeepsItsSize) {
    for (const float density : {1.f, 1.5f, 2.625f, 3.f, 3.5f}) {
        constexpr float kDp[] = {36, 48, 72};
        for (int size = 0; size < 3; ++size) {
            const Size window = CursorView::windowSize(density, size);
            CHECK_EQ(window.w, window.h);
            CHECK(static_cast<int>(window.w) % 2 == 1);
            CHECK(std::fabs(window.w - kDp[size] * density) <= 1);
        }
    }
}

TEST(cursorDragKeepsGrabOffset) {
    CursorFixture f(3, 2);
    f.touch(TouchAction::Down, {510, 790});
    f.touch(TouchAction::Move, {520, 790});  // Moins de 8 dp : le doigt tremble.
    CHECK_EQ(f.actions.take(), "");
    f.touch(TouchAction::Move, {610, 890});
    CHECK_EQ(f.actions.take(), "move 2");
    CHECK_EQ(f.actions.moved.x, 600.f);
    CHECK_EQ(f.actions.moved.y, 900.f);
    f.touch(TouchAction::Move, {511, 790});  // Une fois parti, il suit même près du départ.
    CHECK_EQ(f.actions.take(), "move 2");
    CHECK_EQ(f.actions.moved.x, 501.f);
    f.touch(TouchAction::Up, {511, 790});
    CHECK_EQ(f.actions.take(), "drop 2");
}

TEST(swipeEndMovesOnItsOwn) {
    CursorFixture f(3, 2, CursorView::Part::SwipeEnd);
    f.touch(TouchAction::Down, {510, 790});
    f.touch(TouchAction::Move, {610, 890});
    CHECK_EQ(f.actions.take(), "moveEnd 2");
    CHECK_EQ(f.actions.moved.x, 600.f);
    f.touch(TouchAction::Up, {610, 890});
    CHECK_EQ(f.actions.take(), "drop 2");
}

TEST(swipeEndPointsItsWay) {
    CursorFixture f(1, 1, CursorView::Part::SwipeEnd);
    const auto towards = [&](Point direction) {
        f.view.pointTo(direction);
        return f.settled();
    };
    const Image up = towards({0, -300});
    const Image right = towards({5, 0});
    CHECK(up.pixels != right.pixels);
    CHECK(towards({0, 0}).pixels == up.pixels);  // Sans direction, une flèche quand même.
    // La même flèche, tournée d'un quart de tour.
    const int c = up.w / 2;
    int differences = 0;
    for (int y = 0; y < up.h; ++y) {
        for (int x = 0; x < up.w; ++x) {
            const int a = static_cast<int>(up.at(x, y) >> 24);
            const int b = static_cast<int>(right.at(c - (y - c), x) >> 24);
            if (std::abs(a - b) > 40) ++differences;
        }
    }
    CHECK(differences < 60);
}

TEST(trajectoryJoinsTheTwoEnds) {
    const auto drawn = [](Point from, Point to) {
        Image image(Size{400, 700});
        Canvas canvas = image.canvas();
        drawTrajectory(canvas, {from, to, theme::kWhite}, 3);
        return image;
    };
    const Point from{60, 80};
    const Point to{340, 620};
    const Image image = drawn(from, to);
    int inked = 0;
    for (int y = 0; y < image.h; ++y) {
        for (int x = 0; x < image.w; ++x) {
            if (image.at(x, y) == 0) continue;
            ++inked;
            const Point p{static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f};
            CHECK(distanceToSegment(p, from, to) < 10);
            CHECK(length(p - from) > 40 && length(p - to) > 40);  // La place des deux bouts.
        }
    }
    CHECK(inked > 500);
    CHECK(drawn(from, from).pixels == Image(Size{400, 700}).pixels);  // Trop près : rien.
}

TEST(cursorHoldOpensMenuOnce) {
    for (const bool animate : {true, false}) {
        CursorFixture f(3, 2);
        f.animate = animate;
        f.settled();
        CHECK(!f.draw());
        for (int press = 0; press < 2; ++press) {
            f.touch(TouchAction::Down, f.center);
            f.touch(TouchAction::Move, f.center + Point{10, 10});  // Un léger tremblement.
            for (int i = 0; i < 4; ++i) CHECK(f.draw(0.1f));
            CHECK_EQ(f.actions.take(), "");
            f.draw(0.06f);
            CHECK_EQ(f.actions.take(), "cursorMenu 2");
            for (int i = 0; i < 10; ++i) f.draw(0.1f);
            f.touch(TouchAction::Move, f.center + Point{200, 0});
            f.touch(TouchAction::Up, f.center + Point{200, 0});
            CHECK_EQ(f.actions.take(), "");
        }
        f.settled();
        CHECK(!f.draw());
    }
}

TEST(cursorMoveCancelsHold) {
    CursorFixture f;
    f.touch(TouchAction::Down, f.center);
    f.draw(0.3f);
    f.touch(TouchAction::Move, f.center + Point{30, 0});
    CHECK_EQ(f.actions.take(), "move 1");
    for (int i = 0; i < 10; ++i) f.draw(0.1f);
    CHECK_EQ(f.actions.take(), "");
    f.touch(TouchAction::Up, f.center + Point{30, 0});
    CHECK_EQ(f.actions.take(), "drop 1");
}

TEST(cursorShortTapDoesNothing) {
    for (const TouchAction end : {TouchAction::Up, TouchAction::Cancel}) {
        CursorFixture f;
        f.touch(TouchAction::Down, f.center);
        f.draw(0.2f);
        f.touch(end, f.center);
        for (int i = 0; i < 10; ++i) f.draw(0.1f);
        CHECK_EQ(f.actions.take(), "");
    }
}

TEST(cursorHoldShowsProgress) {
    CursorFixture f;
    const auto ringPixel = [&](float heldFor) {
        Image image(f.metrics().size);
        f.touch(TouchAction::Down, f.center);
        f.draw(image, heldFor);
        f.touch(TouchAction::Up, f.center);
        return image.at(image.w / 2 + 6, image.h / 2 - 21 * 3);  // Juste après midi.
    };
    CHECK_EQ(ringPixel(0.05f), 0u);
    CHECK(ringPixel(0.3f) != 0u);
    f.animate = false;
    CHECK_EQ(ringPixel(0.3f), 0u);
}

// Les couleurs de l'écran sont lues au centre pendant la marche : rien ne doit s'y dessiner.
TEST(runningCursorCenterIsTransparent) {
    std::vector<Cursor> looks(4);
    looks[1].watch = {ScreenRule::Is, 0xFF0000, 10, true};
    looks[2].tint = 0x101010;
    looks[3].ownTiming = true;
    looks[3].enabled = false;
    for (const float density : {1.f, 1.5f, 2.625f, 3.5f}) {
        for (int size = 0; size < 3; ++size) {
            for (const Cursor& look : looks) {
                CursorFixture f(12, 12);
                Cursor& cursor = f.config.cursors.back();
                cursor = look;
                cursor.id = 12;
                f.density = density;
                f.config.cursorSize = size;
                f.running = true;
                Image image = f.settled();
                f.view.pulse();
                for (int frame = 0; frame < 40; ++frame) {
                    f.draw(image);
                    int dirty = 0;
                    for (int y = 0; y < image.h; ++y) {
                        for (int x = 0; x < image.w; ++x) {
                            const Point d{static_cast<float>(x - image.w / 2),
                                          static_cast<float>(y - image.h / 2)};
                            if (length(d) <= 4 * density && image.at(x, y) != 0) ++dirty;
                        }
                    }
                    CHECK_EQ(dirty, 0);
                }
                CHECK(image.painted() > 0);
            }
        }
    }
}

TEST(cursorPulseIsDrawn) {
    CursorFixture f;
    f.running = true;
    const int calm = f.settled().painted();
    f.view.pulse();
    Image image(f.metrics().size);
    CHECK(f.draw(image));
    CHECK(image.painted() > calm);
}

TEST(cursorMarkFollowsConfig) {
    Config config = withCursors(1);
    CursorMark mark = markOf(config.cursors[0], config);
    CHECK(!mark.segmented && !mark.faded);
    CHECK_EQ(mark.number, 0);

    config = withCursors(3);
    Cursor& cursor = config.cursors[2];
    CHECK_EQ(markOf(cursor, config).number, 3);
    cursor.tint = 0x22C55E;
    mark = markOf(cursor, config);
    CHECK(!mark.segmented);
    CHECK_EQ(mark.ring.g, Color::hex(0x22C55E).g);
    cursor.watch = {ScreenRule::IsNot, 0xE11D48, 10, true};
    cursor.enabled = false;
    mark = markOf(cursor, config);
    CHECK(mark.segmented && mark.faded);
    CHECK_EQ(mark.dot.r, Color::hex(0xE11D48).r);
}

TEST(cursorStylesLookDifferent) {
    CursorFixture f;
    Cursor& cursor = f.config.cursors[0];
    const int ringX = CursorView::windowSize(3, 1).w / 2 + 11 * 3;
    const Image original = f.settled();
    CHECK_EQ(original.center(), opaque(0x3D5AFE));
    CHECK_EQ(original.at(ringX, original.h / 2), opaque(0xFFFFFF));

    cursor.tint = 0x22C55E;
    CHECK_EQ(f.settled().at(ringX, original.h / 2), opaque(0x22C55E));

    cursor.ownTiming = true;  // Quatre arcs : l'anneau s'ouvre sur les axes.
    CHECK_EQ(f.settled().at(ringX, original.h / 2), 0u);

    cursor.watch = {ScreenRule::Is, 0xE11D48, 10, true};
    CHECK_EQ(f.settled().center(), opaque(0xE11D48));

    cursor.enabled = false;
    CHECK((f.settled().center() >> 24) < 200);
}

TEST(cursorMarkFitsItsWindow) {
    TextEngine text(std::make_unique<testing::BlockText>());
    constexpr float kU = 4;
    Image image({80 * kU, 80 * kU});
    CursorMark mark = markOf(Cursor{1}, Config{});
    mark.number = 28;
    for (const bool segmented : {false, true}) {
        mark.segmented = segmented;
        for (const float grabbed : {0.f, 1.f}) {
            for (const float running : {0.f, 1.f}) {
                Canvas canvas = image.canvas();
                canvas.clear({0, 0, 0, 0});
                drawCursorMark(canvas, text, {40 * kU, 40 * kU}, kU, mark, running, grabbed);
                int outside = 0;
                for (int y = 0; y < image.h; ++y) {
                    for (int x = 0; x < image.w; ++x) {
                        const bool inside = std::abs(x - image.w / 2) <= 24 * kU &&
                                            std::abs(y - image.h / 2) <= 24 * kU;
                        if (!inside && image.at(x, y) != 0) ++outside;
                    }
                }
                CHECK_EQ(outside, 0);
            }
        }
    }
}

TEST(removedCursorIsBlank) {
    CursorFixture f(1, 7);
    Image image(f.metrics().size);
    CHECK(!f.draw(image));
    CHECK_EQ(image.painted(), 0);
}

// --- Panneau ---------------------------------------------------------------------------------

TEST(panelButtons) {
    PanelFixture f;
    f.drawn();
    CHECK_EQ(f.tap(kLogo), "compact");
    CHECK_EQ(f.tap(kRun), "run");
    CHECK_EQ(f.tap(kCapture), "capture");
    CHECK_EQ(f.tap(kRecord), "record");
    CHECK_EQ(f.tap(kSettings), "menu");
    CHECK_EQ(f.tap(kHide), "overlay");
    f.touch(TouchAction::Down, kRun);
    f.touch(TouchAction::Up, kSettings);  // Relevé ailleurs : l'utilisateur a changé d'avis.
    CHECK_EQ(f.actions.take(), "");
}

TEST(panelStopsOnPress) {
    PanelFixture f;
    f.running = true;
    f.touch(TouchAction::Down, kRun);
    CHECK_EQ(f.actions.take(), "run");
    f.running = false;
    f.touch(TouchAction::Up, kRun);
    CHECK_EQ(f.actions.take(), "");
}

TEST(panelShowsOnlyTheChosenTools) {
    PanelFixture f;
    const float full = PanelView::windowSize(f.u, f.config, false, false).h;
    f.config.tools = {false, true, false};
    CHECK_EQ(f.tap(kRun - Point{0, 5}), "capture");  // Les boutons restants se resserrent.
    CHECK(PanelView::windowSize(f.u, f.config, false, false).h < full - 90 * f.u);
    f.config.tools = {false, false, false};
    CHECK_EQ(f.tap(kRun), "menu");
    CHECK_EQ(f.tap(kLogo), "compact");
}

TEST(panelRecords) {
    using Stage = RecorderState::Stage;
    PanelFixture f;
    const Image idle = f.drawn();
    f.recorder = {Stage::Recording, 7};
    const Image seven = f.drawn();
    CHECK(seven.pixels != idle.pixels);
    f.recorder.seconds = 3 * 3600 + 25 * 60 + 9;  // Le plus long temps affiché tient aussi.
    CHECK(f.drawn().pixels != seven.pixels);
    // L'arrêt agit dès l'appui, comme celui des clics.
    f.touch(TouchAction::Down, kRecord);
    CHECK_EQ(f.actions.take(), "record");
    // La pause : juste dessous, et tout change de couleur.
    f.recorder = {Stage::Recording, 7};
    f.drawn();
    CHECK_EQ(f.tap(kPause), "pause");
    const Image filming = f.drawn();
    f.recorder = {Stage::Paused, 7};
    CHECK(f.drawn().pixels != filming.pixels);
    CHECK_EQ(f.tap(kPause), "pause");
    CHECK_EQ(f.tap(kSettings + kFilming), "menu");
    f.touch(TouchAction::Down, kRecord);
    CHECK_EQ(f.actions.take(), "record");  // S'arrête aussi depuis la pause.
    f.recorder = {Stage::Saving};
    f.touch(TouchAction::Up, kRecord);
    CHECK_EQ(f.actions.take(), "");

    // Le panneau replié garde un témoin.
    f.recorder = {};
    f.config.compact = true;
    f.drawn();
    const Image pill = f.drawn();
    f.recorder = {Stage::Recording, 7};
    CHECK(f.drawn().pixels != pill.pixels);
}

TEST(theLogoTurnsRedWhileFilming) {
    using Stage = RecorderState::Stage;
    // Combien de pixels du logo tirent nettement vers le rouge, le vert ou le bleu.
    const auto count = [](const Image& image, auto wanted) {
        int found = 0;
        for (int y = 0; y < 56 * 3 && y < image.h; ++y) {
            for (int x = 0; x < image.w; ++x) {
                const std::uint32_t c = image.at(x, y);
                found += wanted(c & 0xFF, c >> 8 & 0xFF, c >> 16 & 0xFF) ? 1 : 0;
            }
        }
        return found;
    };
    const auto red = [](auto r, auto g, auto b) { return r > 200 && g < 110 && b < 130; };
    const auto amber = [](auto r, auto g, auto b) { return r > 200 && g > 140 && g < 190 && b < 90; };
    for (const bool compact : {false, true}) {
        PanelFixture f;
        f.config.compact = compact;
        f.drawn();
        CHECK_EQ(count(f.drawn(), red), 0);
        f.recorder = {Stage::Recording, 1};
        const int filming = count(f.drawn(), red);
        CHECK(filming > 600);
        f.recorder = {Stage::Paused, 1};
        CHECK(count(f.drawn(), amber) > 600);
        CHECK_EQ(count(f.drawn(), red), 0);
        f.recorder = {};
        CHECK_EQ(count(f.drawn(), red), 0);
    }
}

namespace {

struct CropFixture {
    Recorder actions;
    TextEngine text{std::make_unique<testing::BlockText>()};
    CropView view{text, actions};
    Screen screen;
    Config config;

    explicit CropFixture(const Screen& s) : screen(s) {
        Layer frozen;
        frozen.resize(static_cast<int>(s.size.w), static_cast<int>(s.size.h));
        view.open(std::move(frozen));
    }
    Metrics metrics() const { return {screen.size, screen.density, screen.fontScale}; }
    Image drawn() {
        Image image(screen.size);
        const Strings strings(config.language);
        Canvas canvas = image.canvas();
        view.draw(canvas, metrics(), {true, false, false, true, config, strings});
        return image;
    }
    void touch(TouchAction action, Point p) { view.touch({action, p, p}, metrics()); }
    void drag(Point from, Point to) {
        touch(TouchAction::Down, from);
        touch(TouchAction::Move, from + (to - from) * 0.5f);
        touch(TouchAction::Move, to);
        touch(TouchAction::Up, to);
    }
};

}  // namespace

TEST(framingAButton) {
    const Screen phone{{1080, 2408}, 3, 1, {}};
    CropFixture f(phone);
    const Image plain = f.drawn();
    // Les deux boutons de la barre : Annuler à gauche, Valider à droite.
    const Point cancel{300, 2408 - (48 + 14 + 23) * 3};
    const Point confirm{780, 2408 - (48 + 14 + 23) * 3};
    f.touch(TouchAction::Down, confirm);
    f.touch(TouchAction::Up, confirm);
    CHECK_EQ(f.actions.take(), "");  // Rien d'entouré : rien à valider.

    f.drag({200, 500}, {560, 640});
    CHECK(f.drawn().pixels != plain.pixels);
    f.touch(TouchAction::Down, confirm);
    f.touch(TouchAction::Up, confirm);
    CHECK_EQ(f.actions.take(), "image");
    CHECK_EQ(f.actions.pick.area.x, 200.f);
    CHECK_EQ(f.actions.pick.area.y, 500.f);
    CHECK_EQ(f.actions.pick.area.w, 360.f);
    CHECK_EQ(f.actions.pick.area.h, 140.f);
    CHECK(f.actions.pick.click == (Point{0.5f, 0.5f}));

    f.drag({560, 640}, {600, 700});  // Un coin.
    f.drag({400, 600}, {300, 560});  // Le point de clic.
    f.drag({500, 520}, {520, 540});  // Le cadre entier.
    f.touch(TouchAction::Down, confirm);
    f.touch(TouchAction::Up, confirm);
    f.actions.take();
    CHECK_EQ(f.actions.pick.area.x, 220.f);
    CHECK_EQ(f.actions.pick.area.y, 520.f);
    CHECK_EQ(f.actions.pick.area.w, 400.f);
    CHECK_EQ(f.actions.pick.area.h, 200.f);
    CHECK(std::fabs(f.actions.pick.click.x - 0.25f) < 0.01f);
    CHECK(std::fabs(f.actions.pick.click.y - 0.3f) < 0.01f);

    f.touch(TouchAction::Down, cancel);
    f.touch(TouchAction::Up, cancel);
    CHECK_EQ(f.actions.take(), "annuler");
}

TEST(aTapAlreadyFrames) {
    for (const Screen& screen : kScreens) {
        CropFixture f(screen);
        const Point at{screen.size.w * 0.5f, screen.size.h * 0.3f};
        const Image plain = f.drawn();
        f.touch(TouchAction::Down, at);
        f.touch(TouchAction::Up, at);
        CHECK(f.drawn().pixels != plain.pixels);
        // Un trait minuscule reste une image assez grande pour être cherchée, et dans l'écran.
        f.drag({screen.size.w - 2, 3}, {screen.size.w - 2 - 12 * screen.density, 4});
        const Point confirm = PickBar::layout(f.metrics(), false, std::nullopt).confirm.center();
        f.touch(TouchAction::Down, confirm);
        f.touch(TouchAction::Up, confirm);
        CHECK(f.actions.take().starts_with("image"));
        const Rect area = f.actions.pick.area;
        CHECK(area.w >= kMinPicture && area.h >= kMinPicture);
        CHECK(area.x >= 0 && area.y >= 0 && area.right() <= screen.size.w && area.bottom() <= screen.size.h);
    }
}

TEST(touchingAText) {
    const Screen phone{{1080, 2408}, 3, 1, {}};
    Recorder actions;
    TextEngine text{std::make_unique<testing::BlockText>()};
    TextPickView view{text, actions};
    const Metrics metrics{phone.size, phone.density, phone.fontScale};
    Config config;
    const auto drawn = [&] {
        Image image(phone.size);
        const Strings strings(config.language);
        Canvas canvas = image.canvas();
        view.draw(canvas, metrics, {true, false, false, true, config, strings});
        return image;
    };
    const auto tap = [&](Point p) {
        view.touch({TouchAction::Down, p, p}, metrics);
        view.touch({TouchAction::Up, p, p}, metrics);
    };
    const Point cancel{300, 2408 - (48 + 14 + 23) * 3};
    const Point confirm{780, 2408 - (48 + 14 + 23) * 3};
    Layer frozen;
    frozen.resize(1080, 2408);
    view.open(std::move(frozen));
    const Image reading = drawn();
    tap(confirm);
    CHECK_EQ(actions.take(), "");  // Rien n'est encore lu.
    view.show({{"Or", {100, 300, 60, 40}, 0},
               {"1", {180, 300, 20, 40}, 0},
               {"250", {210, 300, 60, 40}, 0},
               {"Acheter", {400, 900, 200, 60}, 1}},
              metrics);
    CHECK(drawn().pixels != reading.pixels);
    tap(confirm);
    CHECK_EQ(actions.take(), "");
    tap({800, 1500});  // Loin de tout.
    tap(confirm);
    CHECK_EQ(actions.take(), "");

    tap({500, 990});  // Juste sous le bouton : un doigt n'est pas précis.
    tap(confirm);
    CHECK_EQ(actions.take(), "lu Acheter");
    CHECK(actions.piece.box == (Rect{400, 900, 200, 60}));
    const Point number{230, 320};
    tap(number);
    tap(confirm);
    CHECK_EQ(actions.take(), "lu Or 1 250");
    tap(number);  // Un second appui n'en garde que le nombre, entier.
    tap(confirm);
    CHECK_EQ(actions.take(), "lu 1 250");
    CHECK(actions.piece.box == (Rect{180, 300, 90, 40}));
    tap(number);
    tap(confirm);
    CHECK_EQ(actions.take(), "lu Or 1 250");
    view.touch({TouchAction::Down, {500, 930}, {500, 930}}, metrics);  // Un glissement ne choisit rien.
    view.touch({TouchAction::Move, {500, 1400}, {500, 1400}}, metrics);
    view.touch({TouchAction::Up, {500, 930}, {500, 930}}, metrics);
    tap(confirm);
    CHECK_EQ(actions.take(), "lu Or 1 250");
    tap(cancel);
    CHECK_EQ(actions.take(), "annuler");

    // Écran sans texte, puis vue fermée : rien ne casse.
    view.show({}, metrics);
    drawn();
    tap(confirm);
    CHECK_EQ(actions.take(), "");
    view.close();
    drawn();
    tap(cancel);
    CHECK_EQ(actions.take(), "");
}

// Un bouton de jeu est souvent en bas de l'écran, là où se pose la barre.
TEST(theBarMakesRoom) {
    for (const Screen& screen : kScreens) {
        const Metrics metrics{screen.size, screen.density, screen.fontScale};
        const PickBar low = PickBar::layout(metrics, false, std::nullopt);
        const PickBar high = PickBar::layout(metrics, true, std::nullopt);
        CHECK(high.bar.bottom() < low.bar.y);  // Jamais les deux côtés à la fois.
        CHECK(low.hit(low.move.center(), true) == PickBar::Button::Move);
        CHECK(low.bar.contains(low.move.center()) && !low.confirm.contains(low.move.center()));
        // Ce qui est choisi reste visible, quel que soit le côté voulu.
        CHECK(PickBar::layout(metrics, false, low.bar).onTop);
        CHECK(!PickBar::layout(metrics, true, high.bar).onTop);

        Recorder actions;
        TextEngine text{std::make_unique<testing::BlockText>()};
        TextPickView view{text, actions};
        const auto tap = [&](Point p) {
            view.touch({TouchAction::Down, p, p}, metrics);
            view.touch({TouchAction::Up, p, p}, metrics);
        };
        const auto open = [&](const Words& words) {
            Layer frozen;
            frozen.resize(static_cast<int>(screen.size.w), static_cast<int>(screen.size.h));
            view.open(std::move(frozen));
            view.show(words, metrics);
        };
        const Rect button = Rect::around(low.bar.center(), 40 * low.u, 16 * low.u);
        const Rect title = Rect::around(high.bar.center(), 40 * low.u, 16 * low.u);
        open({{"Acheter", button, 0}});  // Elle s'est mise en haut d'elle-même.
        tap(button.center());
        tap(high.confirm.center());
        CHECK_EQ(actions.take(), "lu Acheter");
        open({{"Titre", title, 0}, {"Acheter", button, 1}});  // Aux deux endroits : la flèche.
        tap(low.move.center());
        tap(button.center());
        tap(high.confirm.center());
        CHECK_EQ(actions.take(), "lu Acheter");

        CropFixture f(screen);  // De même pour entourer une image.
        f.touch(TouchAction::Down, low.move.center());
        f.touch(TouchAction::Up, low.move.center());
        f.touch(TouchAction::Down, button.center());
        f.touch(TouchAction::Up, button.center());
        f.touch(TouchAction::Down, high.confirm.center());
        f.touch(TouchAction::Up, high.confirm.center());
        CHECK_EQ(f.actions.take(), "image");
        CHECK(f.actions.pick.area.contains(button.center()));
    }
}

TEST(theBannerComesAndGoes) {
    TextEngine text(std::make_unique<testing::BlockText>());
    for (const bool animate : {true, false}) {
        for (const Screen& screen : kScreens) {
            const Rect at = BannerView::bounds(screen.size, screen.insets, screen.density);
            CHECK(at.x >= 0 && at.right() <= screen.size.w && at.y >= screen.insets.top);
            BannerView view(text);
            CHECK(!view.visible());
            view.show({true, "Capture réussie", "Dans l'album Helix de la galerie"});
            CHECK(view.visible());
            Image image({at.w, at.h});
            const Metrics metrics{{at.w, at.h}, screen.density, screen.fontScale};
            float seconds = 0;
            int widest = 0;
            for (; view.visible() && seconds < 10; seconds += kFrame) {
                Canvas canvas = image.canvas();
                view.draw(canvas, metrics, animate, kFrame);
                widest = std::max(widest, image.painted());
            }
            CHECK(seconds > 2 && seconds < 4);
            CHECK(widest > 0);
            CHECK_EQ(image.painted(), 0);  // Rien ne reste à l'écran.
        }
    }
}

TEST(panelTellsWhenItIsSaved) {
    PanelFixture f;
    const Image before = f.drawn();
    f.view.showCaptured(true);
    Image image = f.drawn();
    CHECK(image.pixels != before.pixels);
    f.view.showCaptured(false);
    const Image failed = f.drawn();
    CHECK(failed.pixels != image.pixels);
    int frames = 0;
    while (f.draw(image) && frames < 300) ++frames;  // Puis l'icône revient, et rien ne tourne.
    CHECK(frames > 30 && frames < 150);
    CHECK(f.drawn().pixels == before.pixels);
}

TEST(panelDrag) {
    PanelFixture f;
    f.touch(TouchAction::Down, kRun);
    f.touch(TouchAction::Move, kRun, {10, 0});
    CHECK_EQ(f.actions.take(), "");
    f.touch(TouchAction::Move, kRun, {60, 90});
    CHECK_EQ(f.actions.take(), "movePanel");
    CHECK_EQ(f.actions.moved.x, 160.f);
    CHECK_EQ(f.actions.moved.y, 290.f);
    f.touch(TouchAction::Up, kRun, {60, 90});
    CHECK_EQ(f.actions.take(), "dropPanel");
}

TEST(panelFolds) {
    PanelFixture f;
    f.animate = true;
    f.drawn();
    f.config.compact = true;
    Image image(PanelView::windowSize(f.u, f.config, false, false));
    CHECK(f.draw(image));
    CHECK(!f.view.collapsed(f.config));
    for (int i = 0; i < 120; ++i) f.draw(image);
    CHECK(f.view.collapsed(f.config));
    const Size pill = PanelView::windowSize(f.u, f.config, false, true);
    CHECK(pill.h < PanelView::windowSize(f.u, f.config, false, false).h / 4);
    CHECK_EQ(f.tap({pill.w / 2 / f.u, pill.h / 2 / f.u}), "compact");
}

TEST(panelAnnouncesANewVersion) {
    for (const bool compact : {false, true}) {
        PanelFixture f;
        f.config.compact = compact;
        f.drawn();
        const Image before = f.drawn();
        CHECK(!f.update.found({{0, 0, 1}, "", "https://exemple/helix.apk", 0}));
        CHECK(f.drawn().pixels == before.pixels);  // À jour : rien de plus.

        CHECK(f.update.found({{0, 0, 2}, "", "https://exemple/helix.apk", 0}));
        const Image after = f.drawn();
        CHECK(after.w == before.w && after.h == before.h);
        // En haut à droite, entière : elle ne touche pas le bord de la fenêtre.
        const auto changed = [&](int x, int y) {
            const auto i = static_cast<std::size_t>(y * after.w + x);
            return after.pixels[i] != before.pixels[i];
        };
        int corner = 0;
        for (int y = 0; y < after.h; ++y) {
            for (int x = 0; x < after.w; ++x) {
                if (!changed(x, y)) continue;
                CHECK(x > 0 && y > 0 && x < after.w - 1 && y < after.h - 1);
                if (x > after.w / 2 && y < 24 * 3) ++corner;
            }
        }
        CHECK(corner > 12 * 3 * 12 * 3);
        CHECK_EQ(f.tap(kLogo), std::string("compact"));  // Le logo garde son rôle.
    }
}

TEST(panelFitsShortScreens) {
    for (const float density : {1.f, 2.f, 3.f}) {
        const Size screen{640 * density, 320 * density};
        for (int size = 0; size < 3; ++size) {
            Config config;
            config.panelSize = size;
            const float u = PanelView::unit(screen, density, config, true);
            CHECK(PanelView::windowSize(u, config, true, false).h <= screen.h);
            CHECK(u >= 0.8f * density);
        }
    }
}

// --- Écran principal ---------------------------------------------------------------------------

TEST(homeButtonsOnEveryScreen) {
    for (const Screen& screen : kScreens) {
        for (const Language language : {Language::French, Language::English}) {
            HomeFixture f(screen, language);
            f.drawn();
            const auto ready = f.zones();
            CHECK_EQ(ready.size(), 6u);
            for (const char* tool : {"clicker", "capture", "recorder"}) CHECK(ready.contains(tool));
            CHECK(ready.contains("overlay"));
            CHECK(ready.contains("menu"));
            CHECK(ready.contains(other(language)));

            f.service = false;
            f.drawn();
            const auto locked = f.zones();
            CHECK_EQ(locked.size(), 2u);
            CHECK(locked.contains("authorize"));
            CHECK(locked.contains(other(language)));
        }
    }
}

TEST(homeChoosesTheTools) {
    HomeFixture f(kScreens[0], Language::French);
    const auto zones = f.zones();
    const Image all = f.drawn();
    CHECK_EQ(f.tap(zones.at("recorder").center()), "recorder");
    CHECK(f.actions.applied.tools == (Tools{true, true, false}));
    CHECK(f.actions.applied.cursors == f.config.cursors);  // Rien d'autre ne change.
    f.config.tools = f.actions.tools = {false, true, false};
    const Image fewer = f.drawn();
    CHECK(fewer.pixels != all.pixels);
    CHECK_EQ(f.tap(zones.at("clicker").center()), "clicker");
    CHECK(f.actions.applied.tools == (Tools{true, true, false}));
    CHECK_EQ(f.tap(zones.at("menu").center()), "menu");

    // Ce que ce téléphone ne sait pas faire ne s'allume pas : sa page dit pourquoi.
    f.recentAndroid = false;
    CHECK_EQ(f.tap(zones.at("capture").center()), "réglages capture");
    CHECK_EQ(f.tap(zones.at("recorder").center()), "réglages recorder");
    CHECK_EQ(f.tap(zones.at("clicker").center()), "clicker");
}

TEST(holdingACardOpensItsSettings) {
    HomeFixture f(kScreens[0], Language::French);
    const Point card = f.zones().at("recorder").center();
    Image image(f.screen.size);
    f.touch(TouchAction::Down, card);
    int frames = 0;
    while (f.actions.calls.empty() && frames < 200) {
        CHECK(f.draw(image));  // Il faut redessiner tant que le doigt attend.
        ++frames;
    }
    CHECK_EQ(f.actions.take(), "réglages recorder");
    const float seconds = static_cast<float>(frames) * kFrame;
    CHECK(seconds > 0.35f && seconds < 0.6f);
    f.touch(TouchAction::Up, card);
    CHECK_EQ(f.actions.take(), "");  // Sans l'éteindre au passage.
    CHECK(!f.draw(image));

    // Un doigt qui glisse ailleurs n'ouvre rien.
    f.touch(TouchAction::Down, card);
    f.draw(image);
    f.touch(TouchAction::Move, {2, 2});
    for (int i = 0; i < 60; ++i) f.draw(image);
    f.touch(TouchAction::Up, {2, 2});
    CHECK_EQ(f.actions.take(), "");
}

// En haut à gauche l'autoclick, en haut à droite la vidéo, en cartes plus hautes que larges.
TEST(homeCardsStandInTwoColumns) {
    for (const Screen& screen : {Screen{{1080, 2408}, 3, 1, {0, 108, 0, 144}},
                                 Screen{{1080, 2340}, 2.625f, 1, {0, 80, 0, 63}},
                                 Screen{{1440, 3120}, 3.5f, 1, {0, 130, 0, 80}}}) {
        HomeFixture f(screen, Language::French);
        const auto zones = f.zones();
        const Rect clicker = zones.at("clicker");
        const Rect recorder = zones.at("recorder");
        const Rect capture = zones.at("capture");
        CHECK_EQ(clicker.y, recorder.y);
        CHECK(recorder.x > clicker.right() - 1);
        CHECK(capture.y > clicker.bottom() - 1);
        CHECK_EQ(capture.x, clicker.x);
        CHECK(clicker.h > clicker.w);
        // Six places : la troisième ligne tient encore au-dessus de la barre.
        CHECK(capture.bottom() + clicker.h <= zones.at("overlay").y + 8 * screen.density);
    }
}

TEST(homeLanguageTouchIsLargeEnough) {
    constexpr float kProbe = 4;
    for (const Screen& screen : kScreens) {
        HomeFixture f(screen, Language::French);
        f.service = false;
        const Rect zone = f.zones(kProbe)["apply en"];
        // La zone trouvée dépasse la vraie d'un pas de recherche au plus.
        CHECK(zone.w > (40 + kProbe) * screen.density - 1);
        CHECK(zone.h > (40 + kProbe) * screen.density - 1);
    }
}

TEST(homeLanguageChangesNothingElse) {
    HomeFixture f(kScreens[0], Language::French);
    f.config.timing.interval = {250, Unit::Milliseconds};
    f.config.addCursor({0.2f, 0.3f});
    const Point english = f.zones()["apply en"].center();
    CHECK_EQ(f.tap(english), "apply en");
    CHECK(f.actions.applied.timing == f.config.timing);
    CHECK_EQ(f.actions.applied.cursors.size(), 2u);
    const Image french = f.drawn();
    f.config.language = Language::English;
    CHECK(f.drawn().pixels != french.pixels);
    CHECK_EQ(f.tap(english), "");  // Déjà choisie.
}

TEST(homeSlidingOffCancels) {
    HomeFixture f(kScreens[0], Language::French);
    const Point toggle = f.zones()["overlay"].center();
    const Strings strings(f.config.language);
    const UiState state{true, false, false, true, f.config, strings};
    f.view.touch({TouchAction::Down, toggle, toggle}, f.metrics(), state);
    f.view.touch({TouchAction::Move, {5, 5}, {5, 5}}, f.metrics(), state);
    f.view.touch({TouchAction::Up, toggle, toggle}, f.metrics(), state);
    CHECK_EQ(f.actions.take(), "");
}

TEST(blockedAccessIsExplained) {
    for (const Screen& screen : kScreens) {
        for (const Language language : {Language::French, Language::English}) {
            HomeFixture f(screen, language);
            f.service = false;
            // Près du bord gauche : la colonne peut rétrécir une fois l'explication ouverte.
            const float x = f.zones()["authorize"].x + 24 * screen.density;
            f.mayBlock = true;
            const Image closed = f.drawn();
            const float step = 10 * screen.density;

            // De bas en haut : d'abord « Accès refusé ? », puis le bouton, qui mène à la fiche une
            // fois l'explication ouverte.
            float y = screen.size.h - 1;
            for (; y > 0 && f.drawn().pixels == closed.pixels; y -= step) {
                CHECK_EQ(f.tap({x, y}), "");
            }
            CHECK(y > 0);
            bool back = false;
            std::string action;
            for (y = screen.size.h - 1; y > 0 && action.empty(); y -= step) {
                action = f.tap({x, y});
                if (f.drawn().pixels != closed.pixels) continue;
                back = true;  // « Retour » : on rouvre, et on continue.
                f.tap({x, y});
            }
            CHECK(back);
            CHECK_EQ(action, "appInfo");

            // Une fois l'accès donné, l'explication ne revient pas d'elle-même.
            f.service = true;
            f.drawn();
            f.service = false;
            CHECK(f.drawn().pixels == closed.pixels);
        }
    }
}

// --- Mise à jour ------------------------------------------------------------------------------

namespace {

std::string longNotes() {
    std::string notes = "### Nouveau\n";
    for (int i = 0; i < 40; ++i) notes += "- Une ligne du journal assez longue pour être coupée.\n";
    return notes;
}

std::vector<std::string> names(const std::map<std::string, Rect>& zones) {
    std::vector<std::string> all;
    for (const auto& [name, zone] : zones) all.push_back(name);
    return all;
}

using Names = std::vector<std::string>;

}  // namespace

TEST(homeIsUnchangedWithoutUpdate) {
    for (const Screen& screen : kScreens) {
        for (const bool service : {true, false}) {
            HomeFixture f(screen, Language::French);
            f.service = service;
            const Image before = f.drawn();
            f.update.emplace(Version{0, 3, 0});
            CHECK(f.drawn().pixels == before.pixels);
            f.update->found({Version{0, 2, 9}, "- Vieux", "https://exemple/helix.apk", 1});
            CHECK(f.drawn().pixels == before.pixels);
        }
    }
}

TEST(updateAnnouncementTakesEveryTouch) {
    for (const Screen& screen : kScreens) {
        for (const Language language : {Language::French, Language::English}) {
            for (const std::string& notes : {std::string(), longNotes()}) {
                HomeFixture f(screen, language);
                f.offer(notes);
                f.drawn();
                const auto zones = f.zones();
                CHECK(names(zones) == (Names{"dismiss", "install"}));
                // La croix et le bouton se touchent sans viser ; autour, la carte ne fait rien.
                UpdateDialog twin(f.text, f.actions);
                const Strings strings(language);
                twin.follow(f.state(strings));
                const auto l = twin.layout(f.metrics(), screen.insets, f.state(strings));
                const float finger = 40 * screen.density - 1;
                for (const Rect& zone : {l.close, l.action}) {
                    CHECK(zone.w >= finger && zone.h >= finger);
                    CHECK(zone.x >= l.card.x && zone.right() <= l.card.right() + 0.5f);
                    CHECK(zone.y >= l.card.y && zone.bottom() <= l.card.bottom());
                }
                CHECK(l.card.x >= 0 && l.card.right() <= screen.size.w);
                CHECK(l.card.y >= screen.insets.top);
                CHECK(l.card.bottom() <= screen.size.h - screen.insets.bottom);
                CHECK(l.notice.line.y >= l.notes.bottom());
                CHECK(l.notice.line.y + l.notice.height() <= l.action.y);
                f.drawn();
                CHECK_EQ(f.tap(l.version.center()), "");
                CHECK_EQ(f.tap(l.notice.line.center()), "");
                CHECK_EQ(f.tap(l.action.center()), "install");
                CHECK_EQ(f.tap(l.close.center()), "dismiss");
            }
        }
    }
}

TEST(updateLineReplacesTheClosedAnnouncement) {
    for (const Screen& screen : kScreens) {
        for (const Language language : {Language::French, Language::English}) {
            HomeFixture f(screen, language);
            f.offer();
            CHECK_EQ(f.tap({2, 2}), "dismiss");
            f.dismissed();
            f.drawn();
            Names ready{"install", "menu", other(language), "overlay", "clicker", "capture",
                        "recorder"};
            std::sort(ready.begin(), ready.end());
            CHECK(names(f.zones()) == ready);
            f.service = false;
            f.drawn();
            CHECK(names(f.zones()) == (Names{other(language), "authorize", "install"}));
        }
    }
    // Une version encore plus récente s'annonce de nouveau.
    HomeFixture f(kScreens[0], Language::French);
    f.offer();
    f.dismissed();
    CHECK_EQ(f.tap({2, 2}), "");
    f.update->found({Version{0, 4, 0}, "- Mieux", "https://exemple/helix.apk", 1});
    CHECK_EQ(f.tap({2, 2}), "dismiss");
}

TEST(updateShowsItsProgress) {
    for (const bool closed : {false, true}) {
        HomeFixture f(kScreens[0], Language::French);
        UpdateFlow& update = f.offer();
        if (closed) f.dismissed();
        f.drawn();
        const Point button = f.zones().at("install").center();
        const Image offered = f.drawn();

        update.start();
        const Image started = f.drawn();
        CHECK(started.pixels != offered.pixels);
        CHECK_EQ(f.tap(button), "");  // Déjà lancée.
        update.downloaded(600);
        const Image half = f.drawn();
        CHECK(half.pixels != started.pixels);
        update.installing();
        CHECK(f.drawn().pixels != half.pixels);
        CHECK_EQ(f.tap(button), "");

        update.stopped(true);
        f.drawn();
        CHECK_EQ(f.tap(button), "install");  // « Échec : réessayer »
    }
}

TEST(closingTheAnnouncementKeepsTheDownload) {
    HomeFixture f(kScreens[0], Language::French);
    f.offer().start();
    CHECK_EQ(f.tap({2, 2}), "");  // Lancée ailleurs : rien ne s'ouvre tout seul.

    f.offer();
    f.drawn();
    f.update->start();
    f.drawn();
    CHECK_EQ(f.tap({2, 2}), "dismiss");
    f.dismissed();
    CHECK(f.update->stage() == UpdateFlow::Stage::Downloading);
    CHECK_EQ(f.tap({2, 2}), "");
    f.update->stopped(false);  // Annulée dans la fenêtre d'Android : la ligne la propose encore.
    f.drawn();
    CHECK(f.zones().contains("install"));
}

TEST(onlyAnUnknownSizeKeepsRedrawing) {
    for (const bool closed : {false, true}) {
        for (const std::int64_t size : {0, 1000}) {
            HomeFixture f(kScreens[3], Language::French);
            f.animate = true;
            f.offer("- Une chose", size).start();
            f.update->stopped(false);
            if (closed) f.dismissed();
            Image image(f.screen.size);
            int frames = 0;
            while (f.draw(image) && frames < 200) ++frames;
            CHECK(frames < 100);
            f.update->start();
            for (int i = 0; i < 5; ++i) CHECK_EQ(f.draw(image), size == 0);
            f.animate = false;
            CHECK(!f.draw(image));
        }
    }
}

TEST(updateNotesScroll) {
    HomeFixture f(kScreens[0], Language::French);
    f.offer(longNotes());
    const Image top = f.drawn();
    const Point middle{f.screen.size.w / 2, f.screen.size.h / 2};
    const Point button = f.zones().at("install").center();
    f.drawn();
    const auto drag = [&](Point from, Point to) {
        f.touch(TouchAction::Down, from);
        f.touch(TouchAction::Move, from + (to - from) * 0.5f);
        f.touch(TouchAction::Move, to);
        f.touch(TouchAction::Up, to);
        return f.actions.take();
    };
    CHECK_EQ(drag(middle, middle - Point{0, 400}), "");
    const Image lower = f.drawn();
    CHECK(lower.pixels != top.pixels);
    CHECK_EQ(drag(middle, middle + Point{0, 5000}), "");  // Finit hors de la carte.
    CHECK(f.drawn().pixels == top.pixels);
    CHECK_EQ(drag(middle, button), "");
    CHECK_EQ(drag({2, 2}, {2, 600}), "");  // Glisser sur le voile ne ferme pas.
}

TEST(fingerAlreadyDownDoesNotAnswerTheAnnouncement) {
    HomeFixture f(kScreens[0], Language::French);
    const Point toggle = f.zones().at("overlay").center();
    f.touch(TouchAction::Down, toggle);
    f.offer();
    f.drawn();
    f.touch(TouchAction::Up, toggle);
    CHECK_EQ(f.actions.take(), "");
}

// Les aides de fakes.h, dont se servent les tests de l'appli entière.
TEST(updateSpotsMatchTheScreen) {
    const Screen phone{{1080, 2400}, 3, 1, {}};
    HomeFixture f(phone, Language::French);
    const UpdateFlow& flow = f.offer();
    f.drawn();
    const auto spots = testing::update::announcement(f.metrics(), f.config, *flow.release());
    CHECK_EQ(f.tap(spots.action), "install");
    CHECK_EQ(f.tap(spots.close), "dismiss");
    f.dismissed();
    for (const bool service : {true, false}) {
        f.service = service;
        const Point line =
            testing::update::line(f.metrics(), f.config, *flow.release(), service);
        CHECK_EQ(f.tap(line), "install");
    }
}

// Avec des lettres plus larges que les vraies, aucun texte ne doit déborder dans les marges.
TEST(homeTextStaysInsideMargins) {
    for (const Screen& screen : kScreens) {
        for (const Language language : {Language::French, Language::English}) {
            for (int step = 0; step < 4; ++step) {
                HomeFixture f(screen, language);
                f.service = step > 0;
                f.config.overlayVisible = step > 1;
                f.running = step > 2;
                f.config.timing.interval = {123'456'789, Unit::Minutes};
                if (step % 2 == 1) f.offer(longNotes()).start(), f.update->stopped(true);
                const Image image = f.drawn();
                const int margin = static_cast<int>(6 * screen.density);
                int bright = 0;
                for (int y = 0; y < image.h; ++y) {
                    for (int x = 0; x < margin; ++x) {
                        // Le halo du logo est bleu : seul un texte met autant de rouge.
                        if ((image.at(x, y) & 0xFF) > 0x80) ++bright;
                        if ((image.at(image.w - 1 - x, y) & 0xFF) > 0x80) ++bright;
                    }
                }
                CHECK_EQ(bright, 0);
            }
        }
    }
}

// --- Pipette --------------------------------------------------------------------------------------

namespace {

// Un écran dont chaque pixel dit où il est : rouge = colonne, vert = ligne (en dizaines).
Layer gradient(int w, int h) {
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                   static_cast<std::size_t>(x)] =
                0xFF000000u | static_cast<std::uint32_t>(y / 10) << 8 | static_cast<std::uint32_t>(x / 10);
        }
    }
    Layer layer;
    layer.assign(pixels.data(), w, h, static_cast<std::size_t>(w) * 4);
    return layer;
}

std::uint32_t exactPixel(const Layer& image, Point at) {
    const std::uint32_t p = image.row(static_cast<int>(at.y))[static_cast<int>(at.x)];
    return (p & 0xFF) << 16 | (p & 0xFF00) | (p >> 16 & 0xFF);
}

struct PickerFixture {
    Recorder actions;
    TextEngine text{std::make_unique<testing::BlockText>()};
    PickerView picker{text, actions, exactPixel};
    Metrics metrics;

    PickerFixture(Size size, float density, Point start) : metrics{size, density, 1} {
        picker.open(gradient(static_cast<int>(size.w), static_cast<int>(size.h)), start, false);
    }
    void touch(TouchAction action, Point at) { picker.touch({action, at, at}, metrics); }
    // Cherche le bouton en touchant l'écran ligne par ligne : la position exacte ne compte pas.
    bool press(const std::string& expected) {
        for (float y = metrics.size.h - 1; y > 0; y -= 10 * metrics.density) {
            for (const float x : {metrics.size.w * 0.3f, metrics.size.w * 0.7f}) {
                PickerView probe = picker;
                probe.touch({TouchAction::Down, {x, y}, {x, y}}, metrics);
                probe.touch({TouchAction::Up, {x, y}, {x, y}}, metrics);
                if (!actions.calls.empty() && actions.calls.back() == expected) return true;
                actions.calls.clear();
            }
        }
        return false;
    }
};

std::string colorAtPoint(float x, float y) {
    const auto red = static_cast<std::uint32_t>(x) / 10;
    const auto green = static_cast<std::uint32_t>(y) / 10;
    return "couleur " + std::to_string(red << 16 | green << 8);
}

}  // namespace

TEST(picker_starts_under_the_cursor) {
    PickerFixture f({1080, 2400}, 3, {305, 1207});
    CHECK(f.press(colorAtPoint(305, 1207)));  // Valider tout de suite.
    CHECK(f.press("annuler"));
}

TEST(picker_follows_the_finger) {
    PickerFixture f({1080, 2400}, 3, {305, 1207});
    f.touch(TouchAction::Down, {900, 500});  // Loin du point : il vient sous le doigt.
    CHECK(f.press(colorAtPoint(900, 500)));
    f.touch(TouchAction::Move, {905, 520});
    f.touch(TouchAction::Up, {905, 520});
    f.touch(TouchAction::Down, {925, 560});  // Tout près : il garde son écart.
    f.touch(TouchAction::Move, {935, 580});
    f.touch(TouchAction::Up, {935, 580});
    CHECK(f.press(colorAtPoint(915, 540)));
    f.touch(TouchAction::Down, {500, 500});
    f.touch(TouchAction::Move, {-50, 5000});  // Jamais hors de l'écran.
    CHECK(f.press(colorAtPoint(0, 2399)));
}

TEST(picker_buttons_stay_reachable_everywhere) {
    struct Screen {
        Size size;
        float density;
    };
    for (const Screen& s : {Screen{{1080, 2400}, 3}, Screen{{2400, 1080}, 3}, Screen{{480, 800}, 1.5f},
                            Screen{{1600, 2560}, 2}, Screen{{1080, 1100}, 3}}) {
        for (const float y : {0.02f, 0.5f, 0.98f}) {
            for (const float x : {0.02f, 0.98f}) {
                PickerFixture f(s.size, s.density, {s.size.w * x, s.size.h * y});
                CHECK(f.press("annuler"));
                CHECK(f.press(colorAtPoint(s.size.w * x, s.size.h * y)));
            }
        }
    }
}

HELIX_TEST_MAIN()
