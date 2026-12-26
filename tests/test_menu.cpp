// Le menu de réglages, sans Android : de vraies touches sur de vraies pages. Les lignes sont
// trouvées par leur libellé, jamais par des coordonnées écrites en dur.

#include "support/check.h"
#include "support/fakes.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ui/menu/clicker_page.h"
#include "ui/menu/color_page.h"
#include "ui/menu/cursor_page.h"
#include "ui/menu/general_page.h"
#include "ui/menu/host.h"
#include "ui/menu/menu_view.h"
#include "ui/menu/number_page.h"
#include "ui/menu/scenario_page.h"
#include "ui/menu/tool_pages.h"

using namespace helix;
using menu::Host;
using menu::NumberPage;
using menu::PlacedRow;
using menu::Row;

namespace {

// Applique vraiment les changements, et compte ce qui est demandé.
struct FakeActions final : testing::NoActions {
    Config config;
    int applied = 0;
    int saved = 0;  // Appels avec `final`.
    int picked = 0;
    int imagesAdded = 0;
    int chosen = 0;
    int tested = 0;
    ConditionRef asked{};
    int placed = 0;
    int testedScenario = 0;
    int textsAdded = 0;
    int chosenText = 0;
    int closed = 0;
    int shown = 0;
    int searches = 0;
    int taken = 0;

    void applyConfig(const Config& next, bool final) override {
        config = next;
        ++applied;
        saved += final;
    }
    void addCursor() override { config.addCursor({0.5f, 0.5f}); }
    void removeCursor(int id) override { config.removeCursor(id); }
    void takeColorUnder(int id) override { taken = id; }
    void openColorPicker(ConditionRef ref) override { picked = ref.cursor, asked = ref; }
    void choosePlace(int scenario) override { placed = scenario; }
    void chooseImage(ConditionRef ref) override {
        asked = ref;
        (ref == ConditionRef::ofCursor(ConditionRef::kNew) ? imagesAdded : chosen) += ref.cursor == ConditionRef::kNew ? 1 : ref.cursor;
    }
    void chooseText(ConditionRef ref) override {
        asked = ref;
        (ref == ConditionRef::ofCursor(ConditionRef::kNew) ? textsAdded : chosenText) += ref.cursor == ConditionRef::kNew ? 1 : ref.cursor;
    }
    void testWatch(ConditionRef ref) override { tested = ref.cursor, asked = ref; }
    void testScenario(int id) override { testedScenario = id; }
    void closeMenu() override { ++closed; }
    void showUpdate() override { ++shown; }
    void searchUpdate() override { ++searches; }
    void addGeneralConfig() override { config.addGeneral(); }
    void removeConfig(int id) override { config.removeProfile(id); }
};

// Une seule image, numéro 1.
struct OnePicture final : Pictures {
    Picture picture{240, 90, std::vector<std::uint32_t>(240 * 90, 0xFF3080E0u)};
    const Picture* find(int id) const override { return id == 1 ? &picture : nullptr; }
};

struct Fixture {
    FakeActions actions;
    OnePicture pictures;
    TextEngine text{std::make_unique<testing::BlockText>()};
    Host host{text, actions};
    Metrics metrics{{1080, 2408}, 3, 1};
    Strings strings;
    bool animate = false;
    bool canCapture = true;
    bool canRecord = true;
    std::optional<UpdateFlow> update{Version{0, 3, 0}};
    std::optional<AppInfo> app;

    explicit Fixture(int cursors = 1, Language language = Language::French) {
        actions.config.language = language;
        while (static_cast<int>(config().cursors.size()) < cursors) config().addCursor({});
        openClicker();
    }

    Config& config() { return actions.config; }
    Cursor& cursor(int id) { return *config().find(id); }

    UiState state() {
        strings = Strings(config().language);
        return {true,     false,   animate, canCapture,
                config(), strings, update ? &*update : nullptr,
                true,     false,   app ? &*app : nullptr,
                canRecord, {},      &pictures};
    }
    std::string t(Text id) { return Strings(config().language)(id); }
    std::string title() {
        const UiState s = state();
        return host.title(s);
    }
    Host::Layout layout() {
        const UiState s = state();
        return host.layout(metrics, s);
    }

    void openGeneral() {
        host.open(std::make_unique<menu::GeneralPage>(host, actions));
    }
    void openClicker() {
        openGeneral();
        host.push(std::make_unique<menu::ClickerPage>(host, actions));
    }
    void openCursor(int id) {
        openClicker();
        host.push(std::make_unique<menu::CursorPage>(host, actions, id));
    }

    void touch(TouchAction action, Point at) {
        const UiState s = state();
        host.touch({action, at, at}, metrics, s);
    }
    void tapAt(Point at) {
        touch(TouchAction::Down, at);
        touch(TouchAction::Up, at);
    }
    // Un glissement assez long pour être reconnu, terminé exactement en `to`.
    void drag(Point from, Point to, TouchAction end = TouchAction::Up) {
        touch(TouchAction::Down, from);
        touch(TouchAction::Move, from + (to - from) * 0.5f);
        touch(TouchAction::Move, to);
        touch(end, to);
    }
    void scrollBy(float dp) {
        const Point middle = layout().viewport.center();
        const float px = dp * metrics.density;
        const float slop = (px > 0 ? 9.f : -9.f) * metrics.density;
        touch(TouchAction::Down, middle);
        touch(TouchAction::Move, middle - Point{0, slop});
        touch(TouchAction::Move, middle - Point{0, slop + px});
        touch(TouchAction::Up, middle - Point{0, slop + px});
    }

    bool has(Text label) { return layout().find(t(label)) != nullptr; }
    Row row(const std::string& label) {
        const Host::Layout l = layout();
        const PlacedRow* placed = l.find(label);
        CHECK(placed != nullptr);
        return placed ? placed->row : Row{};
    }
    Row row(Text label) { return row(t(label)); }

    // Fait défiler jusqu'à la zone voulue, et renvoie son centre.
    Point reveal(const std::string& label, std::size_t zone = 0) {
        for (int i = 0; i < 40; ++i) {
            const Host::Layout l = layout();
            const PlacedRow* placed = l.find(label);
            if (!placed || zone >= placed->zones.size()) break;
            const Rect target = placed->zones[zone];
            // À un pixel près : la dernière ligne peut finir au ras du bord.
            if (target.y >= l.viewport.y - 1 && target.bottom() <= l.viewport.bottom() + 1) {
                return target.center();
            }
            scrollBy((target.center().y - l.viewport.center().y) / metrics.density);
        }
        helix::testing::fail(__FILE__, __LINE__, "zone introuvable : " + label);
        return {-1, -1};
    }
    void tap(const std::string& label, std::size_t zone = 0) { tapAt(reveal(label, zone)); }
    void tap(Text label, std::size_t zone = 0) { tap(t(label), zone); }

    void key(int zone) {
        for (const auto& z : layout().bodyZones) {
            if (z.id == zone) return tapAt(z.rect.center());
        }
        helix::testing::fail(__FILE__, __LINE__, "touche introuvable");
    }
    void type(const std::string& keys) {
        for (const char c : keys) key(c == ',' ? int{NumberPage::kSeparator} : c - '0');
    }
    void unit(int index) { key(NumberPage::kFirstUnit + index); }
    void confirm() { key(NumberPage::kConfirm); }

    // Renvoie ce que rend draw(), et garde l'image pour l'examiner.
    std::vector<std::uint32_t> pixels;
    bool draw(float dt = 0.016f) {
        const int w = static_cast<int>(metrics.size.w);
        const int h = static_cast<int>(metrics.size.h);
        pixels.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0);
        Canvas canvas(pixels.data(), w, h, static_cast<std::size_t>(w) * 4);
        const UiState s = state();
        return host.draw(canvas, metrics, s, dt);
    }
};

constexpr Language kBoth[] = {Language::French, Language::English};

}  // namespace

// --- Page générale ----------------------------------------------------------------------------

TEST(general_lists_the_tools_in_both_languages) {
    for (const Language language : kBoth) {
        Fixture f(3, language);
        f.openGeneral();
        CHECK_EQ(f.title(), f.t(Text::Settings));
        CHECK(f.layout().back.w == 0);
        for (const Text label :
             {Text::Tools, Text::Clicker, Text::Capture, Text::Recorder, Text::Display,
              Text::PanelSize, Text::CursorSize, Text::PanelOpacity, Text::LanguageLabel}) {
            CHECK(f.has(label));
        }
        for (const Text tool : {Text::Clicker, Text::Capture, Text::Recorder}) {
            // L'interrupteur agit sans quitter la liste, et le nom ouvre la page.
            f.openGeneral();
            f.tap(tool, 1);
            CHECK_EQ(f.title(), f.t(Text::Settings));
            CHECK_EQ(f.row(tool).current, 0);
            f.tap(tool, 1);
            CHECK_EQ(f.row(tool).current, 1);
            f.tap(tool, 0);
            CHECK_EQ(f.title(), f.t(tool));
            f.tap(Text::UseTool);
            f.tapAt(f.layout().back.center());
            CHECK_EQ(f.row(tool).current, 0);
        }
        CHECK(f.config().tools == (Tools{false, false, false}));
        f.openClicker();
        CHECK(f.has(Text::ClickerOffNote));
        f.tap(Text::UseTool);
        CHECK(f.config().tools == (Tools{true, false, false}));
        CHECK(!f.has(Text::ClickerOffNote));
    }
}

TEST(capture_quality) {
    for (const Language language : kBoth) {
        Fixture f(1, language);
        f.openGeneral();
        f.tap(Text::Capture, 0);
        const std::string full = Strings(language).percent(100);
        CHECK_EQ(f.row(Text::Quality).value, Strings(language)(Text::LosslessValue, full));
        const Point at = f.reveal(f.t(Text::Quality));
        const Rect track = f.layout().find(f.t(Text::Quality))->control;
        f.tapAt({track.x + track.w / 2, at.y});
        CHECK_EQ(f.config().captureQuality, 55);
        CHECK_EQ(f.row(Text::Quality).value, Strings(language).percent(55));
        f.tapAt({track.right(), at.y});
        CHECK_EQ(f.config().captureQuality, kLossless);
    }
}

TEST(recorder_options) {
    for (const Language language : kBoth) {
        Fixture f(1, language);
        f.openGeneral();
        f.tap(Text::Recorder);
        CHECK(f.has(Text::RecorderNote));
        CHECK_EQ(f.row(Text::Quality).current, 2);  // Au mieux, d'office.
        f.tap(Text::Quality, 1);
        f.tap(Text::FrameRate, 0);
        CHECK(!f.has(Text::SoundAppsNote));
        f.tap(Text::SoundLabel, 1);
        CHECK(f.has(Text::SoundAppsNote));
        CHECK(f.config().recording == (Recording{1, false, Sound::Apps}));
        f.tap(Text::SoundLabel, 2);
        CHECK(f.config().recording.sound == Sound::Microphone);
        CHECK(!f.has(Text::SoundAppsNote));
    }
}

TEST(tools_say_which_android_they_need) {
    Fixture f;
    f.canCapture = f.canRecord = false;
    f.openGeneral();
    f.tap(Text::Capture);
    CHECK(f.has(Text::CaptureNeedsNewerAndroid) && !f.has(Text::UseTool));
    f.openGeneral();
    f.tap(Text::Recorder);
    CHECK(f.has(Text::RecorderNeedsNewerAndroid) && !f.has(Text::Quality));
}

TEST(clicker_lists_everything_in_both_languages) {
    for (const Language language : kBoth) {
        Fixture f(3, language);
        CHECK_EQ(f.title(), f.t(Text::Clicker));
        for (const Text label :
             {Text::UseTool, Text::Configuration, Text::AllCursors, Text::Interval,
              Text::PressDuration, Text::ClickCount, Text::Cursors, Text::AddCursor,
              Text::YourFinger, Text::PauseOnTouch}) {
            CHECK(f.has(label));
        }
        CHECK_EQ(f.row(Text::Interval).value, std::string("100 ms"));
        CHECK_EQ(f.row(Text::PressDuration).value, f.t(Text::Automatic));
        CHECK_EQ(f.row(Text::ClickCount).value, f.t(Text::Unlimited));
    }
}

TEST(clicker_summarises_each_cursor) {
    Fixture f(5);
    f.cursor(2).trigger = Trigger::After;
    f.cursor(2).linkedTo = 1;
    f.cursor(3).watch.rule = ScreenRule::Is;
    f.cursor(4).enabled = false;
    f.cursor(5).ownTiming = true;
    f.cursor(5).timing.interval = {1500, Unit::Seconds};
    CHECK_EQ(f.row("Curseur 1").value, std::string("100 ms"));
    CHECK_EQ(f.row("Curseur 2").value, std::string("Après le 1"));
    CHECK_EQ(f.row("Curseur 3").value, std::string("Couleur"));
    CHECK_EQ(f.row("Curseur 4").value, std::string("Désactivé"));
    CHECK_EQ(f.row("Curseur 5").value, std::string("1,5 s"));
    CHECK(f.row("Curseur 1").mark.has_value());
    // Suivre un curseur désactivé, c'est ne jamais cliquer : la liste et la page le disent.
    f.cursor(2).linkedTo = 4;
    CHECK_EQ(f.row("Curseur 2").value, std::string("Le 4 est désactivé"));
    f.openCursor(2);
    CHECK(f.layout().find("Le curseur 4 est désactivé : celui-ci ne cliquera pas.") != nullptr);
}

TEST(general_choices_apply) {
    Fixture f;
    f.openGeneral();
    f.tap(Text::PanelSize, 2);
    f.tap(Text::CursorSize, 0);
    CHECK_EQ(f.config().panelSize, 2);
    CHECK_EQ(f.config().cursorSize, 0);
    CHECK_EQ(f.actions.saved, 2);
    f.tap(Text::LanguageLabel, 1);
    CHECK(f.config().language == Language::English);
    CHECK_EQ(f.title(), std::string("Settings"));
    CHECK(f.has(Text::PanelOpacity));
}

TEST(clicker_adds_cursors_up_to_the_limit) {
    Fixture f;
    f.tap(Text::AddCursor);
    CHECK_EQ(f.config().cursors.size(), std::size_t{2});
    CHECK(f.layout().find("Curseur 2") != nullptr);
    while (f.config().addCursor({})) {
    }
    CHECK(!f.row(Text::AddCursor).enabled);
    f.tap(Text::AddCursor);
    CHECK_EQ(f.config().cursors.size(), kMaxCursors);
}

TEST(update_check) {
    for (const Language language : kBoth) {
        Fixture f(1, language);
        f.openGeneral();
        CHECK(f.row(Text::CheckUpdates).current == 1);
        const Host::Layout l = f.layout();
        CHECK(l.rows.back().row.kind == Row::Kind::Note);  // Tout en bas de la page.
        CHECK_EQ(l.rows.back().row.label, f.t(Text::CheckUpdatesNote));
        CHECK_EQ(l.rows[l.rows.size() - 3].row.label, f.t(Text::Updates));
        f.tap(Text::CheckUpdates);
        CHECK(!f.config().checkUpdates);
        f.update.reset();
        CHECK(!f.has(Text::Updates));
    }
}

TEST(installed_version_shows_its_notes) {
    for (const Language language : kBoth) {
        Fixture f(1, language);
        for (const Version version : {Version{0, 0, 2}, Version{0, 0, 3}}) {
            f.update.emplace(version);
            f.openGeneral();
            const std::string name = "Helix " + toString(version);
            CHECK_EQ(f.layout().rows.front().row.label, name);
            f.tapAt(f.layout().rows.front().zones.front().center());
            CHECK_EQ(f.title(), name);
            CHECK(f.layout().rows.size() >= 2u);
            CHECK(!f.has(Text::NoNotes));
        }
        f.update.emplace(Version{9, 9, 9});  // Une version d'essai, absente du journal.
        f.openGeneral();
        f.tapAt(f.layout().rows.front().zones.front().center());
        CHECK(f.has(Text::NoNotes));
    }
}

TEST(looking_for_an_update_by_hand) {
    for (const Language language : kBoth) {
        Fixture f(1, language);
        f.openGeneral();
        CHECK_EQ(f.layout().rows[1].row.label, f.t(Text::SearchUpdate));  // Sous la version.
        CHECK_EQ(f.row(Text::SearchUpdate).value, std::string());
        f.tap(Text::SearchUpdate);
        CHECK_EQ(f.actions.searches, 1);

        f.update->beginSearch();
        CHECK_EQ(f.row(Text::SearchUpdate).value, f.t(Text::Searching));
        f.tapAt(f.layout().rows[1].rect.center());  // Une seule à la fois.
        CHECK_EQ(f.actions.searches, 1);
        f.update->found({{0, 3, 0}, "", "https://exemple/helix.apk", 100});
        CHECK_EQ(f.row(Text::SearchUpdate).value, f.t(Text::UpToDate));
        CHECK(!f.has(Text::SearchFailedNote));

        f.update->beginSearch();
        f.update->searchFailed();
        CHECK_EQ(f.row(Text::SearchUpdate).value, f.t(Text::SearchFailed));
        CHECK(f.has(Text::SearchFailedNote));

        // Trouvée : elle prend la première place, il n'y a plus rien à chercher.
        f.update->beginSearch();
        f.update->found({{0, 4, 0}, "", "https://exemple/helix.apk", 100});
        CHECK(!f.has(Text::SearchUpdate));
        CHECK_EQ(f.layout().rows.front().row.label, f.t(Text::NewVersion));
    }
}

TEST(new_version_comes_first) {
    for (const Language language : kBoth) {
        Fixture f(2, language);
        f.openGeneral();
        CHECK(!f.has(Text::NewVersion));
        CHECK_EQ(f.layout().rows.front().row.label, std::string("Helix 0.3.0"));
        f.update->found({{0, 4, 0}, "", "https://exemple/helix.apk", 100});
        CHECK_EQ(f.row(Text::NewVersion).value, std::string("0.4.0"));
        const auto y = [&](Text label) { return f.layout().find(f.t(label))->rect.y; };
        CHECK(y(Text::NewVersion) < y(Text::Tools));
        CHECK_EQ(f.layout().rows.front().row.label, f.t(Text::NewVersion));  // À la même place.
        f.tap(Text::NewVersion);
        CHECK_EQ(f.actions.shown, 1);
        f.update->start();
        CHECK(!f.has(Text::NewVersion));
        CHECK(f.has(Text::UpdateDownloading));
    }
}

TEST(general_configs) {
    for (const Language language : kBoth) {
        Fixture f(1, language);
        CHECK_EQ(f.row(Text::Configuration).value, Strings(language)(Text::ConfigNumber, "1"));
        f.tap(Text::Configuration);
        CHECK_EQ(f.title(), f.t(Text::Configurations));
        CHECK_EQ(f.row(Text::GeneralConfig).options.size(), std::size_t{1});
        CHECK(!f.has(Text::AppConfigs));

        f.config().timing.interval = {70, Unit::Milliseconds};
        f.tap(Text::AddConfig);
        CHECK_EQ(f.row(Text::GeneralConfig).current, 1);  // La nouvelle, copie de la première.
        CHECK_EQ(f.config().timing.interval.ms, 70);
        const int second = f.config().generalProfile;
        f.tap(Text::GeneralConfig, 0);
        CHECK(f.config().generalProfile != second);
        f.tap(Text::GeneralConfig, 1);
        CHECK_EQ(f.config().generalProfile, second);

        // Deux appuis pour supprimer, et jamais la dernière.
        const std::string remove = Strings(language)(Text::DeleteConfig, "2");
        f.tap(remove);
        CHECK_EQ(f.config().profiles.size(), 2u);
        f.tap(remove);
        CHECK_EQ(f.config().profiles.size(), 1u);
        CHECK_EQ(f.row(Text::GeneralConfig).options.size(), std::size_t{1});
        while (f.config().addGeneral()) {}
        CHECK(!f.row(Text::AddConfig).enabled);
    }
}

TEST(app_configs) {
    for (const Language language : kBoth) {
        Fixture f(2, language);
        f.tap(Text::Configuration);
        CHECK(f.has(Text::NoAppInFront));
        f.app = AppInfo{"com.jeu", "Mon jeu"};
        CHECK(!f.has(Text::NoAppInFront));
        const std::string own = Strings(language)(Text::OwnConfig, "Mon jeu");
        CHECK_EQ(f.row(own).current, 0);
        f.tap(own);
        CHECK_EQ(f.row(own).current, 1);
        CHECK_EQ(f.config().appProfile("com.jeu")->setup.cursors.size(), 2u);

        // Sa page, d'où l'endormir ou la supprimer sans ouvrir l'appli.
        CHECK_EQ(f.row("Mon jeu").value, Strings(language)(Text::ManyCursors, "2"));
        f.tap(std::string("Mon jeu"));
        CHECK_EQ(f.title(), std::string("Mon jeu"));
        f.tap(Text::LoadWhenOpened);
        CHECK(!f.config().appProfile("com.jeu")->on);
        f.tapAt(f.layout().back.center());
        CHECK_EQ(f.row(own).current, 0);
        CHECK_EQ(f.row("Mon jeu").value, f.t(Text::SummaryOff));
        f.tap(own);  // Réveille la même.
        CHECK_EQ(f.config().profiles.size(), 2u);
        f.tap(std::string("Mon jeu"));
        f.tap(Text::DeleteThisConfig);
        f.tap(Text::DeleteThisConfig);
        CHECK_EQ(f.title(), f.t(Text::Configurations));  // Sa page se ferme avec elle.
        CHECK(!f.has(Text::AppConfigs));
    }
}

TEST(keeping_the_screen_on) {
    Fixture f(1);
    f.openGeneral();
    CHECK(!f.has(Text::KeepAwakeNote));
    f.tap(Text::KeepAwake);
    CHECK(f.config().keepAwake);
    CHECK(f.has(Text::KeepAwakeNote));
}

TEST(pause_on_touch) {
    for (const Language language : kBoth) {
        Fixture f(2, language);
        // Après les curseurs.
        const auto y = [&](Text label) { return f.layout().find(f.t(label))->rect.y; };
        CHECK(y(Text::AddCursor) < y(Text::YourFinger));

        CHECK(!f.has(Text::ResumeAfter));
        CHECK(!f.has(Text::PauseNote));
        f.tap(Text::PauseOnTouch);
        CHECK(f.config().pauseOnTouch);
        CHECK(f.has(Text::PauseNote));
        CHECK_EQ(f.row(Text::ResumeAfter).value,
                 std::string(language == Language::French ? "1,5 s" : "1.5 s"));

        f.tap(Text::ResumeAfter);
        CHECK_EQ(f.title(), f.t(Text::ResumeAfter));
        CHECK_EQ(f.layout().bodyZones.size(), std::size_t{4 + 12 + 1});  // Toutes les unités.
        f.unit(2);
        f.type("0,5");
        f.confirm();
        CHECK(f.config().resumeAfter == (Duration{30'000, Unit::Minutes}));

        // Éteint, le délai reste en mémoire.
        f.tap(Text::PauseOnTouch);
        CHECK(!f.config().pauseOnTouch);
        CHECK(!f.has(Text::ResumeAfter));
        CHECK(f.config().resumeAfter == (Duration{30'000, Unit::Minutes}));
    }
}

TEST(opacity_moves_by_five_and_saves_once) {
    Fixture f;
    f.openGeneral();
    const Point knob = f.reveal(f.t(Text::PanelOpacity));
    const Rect track = f.layout().find(f.t(Text::PanelOpacity))->control;
    f.touch(TouchAction::Down, {track.right(), knob.y});
    f.touch(TouchAction::Move, {track.x + track.w * 0.61f, knob.y});
    CHECK_EQ(f.config().panelOpacity, 70);
    CHECK_EQ(f.actions.saved, 0);
    f.touch(TouchAction::Move, {-500, knob.y});
    CHECK_EQ(f.config().panelOpacity, kMinOpacity);
    CHECK_EQ(f.actions.saved, 0);
    f.touch(TouchAction::Up, {5000, knob.y});
    CHECK_EQ(f.config().panelOpacity, 100);
    CHECK_EQ(f.actions.saved, 1);

    f.tapAt({track.x + track.w / 2, knob.y});  // Un simple appui suffit aussi.
    CHECK_EQ(f.config().panelOpacity, 60);
    CHECK_EQ(f.actions.saved, 2);
}

TEST(interrupted_slide_is_still_saved) {
    Fixture f;
    f.openGeneral();
    const Point knob = f.reveal(f.t(Text::PanelOpacity));
    const Rect track = f.layout().find(f.t(Text::PanelOpacity))->control;
    f.drag({track.right(), knob.y}, {track.x, knob.y}, TouchAction::Cancel);
    CHECK_EQ(f.config().panelOpacity, kMinOpacity);
    CHECK_EQ(f.actions.saved, 1);
}

// --- Clavier ----------------------------------------------------------------------------------

TEST(keypad_edits_the_interval_in_both_languages) {
    for (const Language language : kBoth) {
        Fixture f(1, language);
        f.tap(Text::Interval);
        CHECK_EQ(f.title(), f.t(Text::Interval));
        f.unit(3);
        f.type("2,5");
        f.confirm();
        CHECK(f.config().timing.interval == (Duration{9'000'000, Unit::Hours}));
        CHECK_EQ(f.title(), f.t(Text::Clicker));
        CHECK_EQ(f.row(Text::Interval).value,
                 std::string(language == Language::French ? "2,5 h" : "2.5 h"));
        // Rouvert, il reprend la valeur, et valider sans rien toucher ne la change pas.
        f.tap(Text::Interval);
        f.confirm();
        CHECK(f.config().timing.interval == (Duration{9'000'000, Unit::Hours}));
    }
}

TEST(keypad_accepts_zero) {
    Fixture f;
    f.tap(Text::Interval);
    f.type("0");
    f.confirm();
    CHECK_EQ(f.config().timing.interval.ms, std::int64_t{0});
}

TEST(keypad_typing_rules) {
    Fixture f;
    const UiState s = f.state();
    auto page = std::make_unique<NumberPage>(
        f.host, s.strings,
        menu::NumberSpec{Text::Interval, Text::HintInterval, {Unit::Milliseconds, Unit::Seconds},
                         {100, Unit::Milliseconds}, kMaxDurationMs, [](Config&, Duration) {}});
    const NumberPage& number = *page;
    f.host.push(std::move(page));
    CHECK_EQ(number.input(), std::string("100"));

    f.type("5");  // La première touche remplace.
    CHECK_EQ(number.input(), std::string("5"));
    f.type(",");  // Pas de décimales en millisecondes.
    CHECK_EQ(number.input(), std::string("5"));
    f.type("1234567");  // Six chiffres au plus.
    CHECK_EQ(number.input(), std::string("512345"));

    f.unit(1);
    f.type(",,98765");  // Une seule virgule, trois décimales au plus.
    CHECK_EQ(number.input(), std::string("512345,987"));
    f.key(NumberPage::kBackspace);
    CHECK_EQ(number.input(), std::string("512345,98"));
    f.unit(0);  // Revenir aux millisecondes retire les décimales.
    CHECK_EQ(number.input(), std::string("512345"));
    for (int i = 0; i < 8; ++i) f.key(NumberPage::kBackspace);
    CHECK_EQ(number.input(), std::string());
    f.unit(1);
    f.type(",5");
    CHECK_EQ(number.input(), std::string("0,5"));
    f.key(NumberPage::kBackspace);
    f.key(NumberPage::kBackspace);
    f.type("07");  // Pas de zéro inutile en tête.
    CHECK_EQ(number.input(), std::string("7"));
}

TEST(first_backspace_clears_the_old_value) {
    Fixture f;
    f.tap(Text::Interval);
    f.key(NumberPage::kBackspace);
    f.type("7");
    f.confirm();
    CHECK_EQ(f.config().timing.interval.ms, std::int64_t{7});
}

TEST(keypad_respects_limits) {
    Fixture f;
    f.tap(Text::PressDuration);
    CHECK_EQ(f.layout().bodyZones.size(), std::size_t{2 + 12 + 1});  // ms et s seulement.
    f.unit(1);
    f.type("999");
    f.confirm();
    CHECK(f.config().timing.press == (Duration{kMaxPressMs, Unit::Seconds}));

    f.tap(Text::ClickCount);
    CHECK_EQ(f.layout().bodyZones.size(), std::size_t{12 + 1});  // Aucune unité.
    f.type("9,99999");
    f.confirm();
    CHECK_EQ(f.config().timing.clickLimit, kMaxClickLimit);
    CHECK_EQ(f.row(Text::ClickCount).value, std::string("999999"));
}

TEST(back_leaves_the_value_alone) {
    Fixture f;
    f.tap(Text::Interval);
    f.type("7");
    f.tapAt(f.layout().back.center());
    CHECK_EQ(f.title(), f.t(Text::Clicker));
    CHECK_EQ(f.config().timing.interval.ms, std::int64_t{100});
    CHECK_EQ(f.actions.applied, 0);
}

// --- Page d'un curseur ------------------------------------------------------------------------

TEST(cursor_page_opens_from_the_list) {
    for (const Language language : kBoth) {
        Fixture f(3, language);
        const std::string label = Strings(language)(Text::CursorNumber, "2");
        f.tap(label);
        CHECK_EQ(f.title(), label);
        f.tap(Text::CursorEnabled);
        CHECK(!f.cursor(2).enabled);
        CHECK(f.cursor(1).enabled && f.cursor(3).enabled);
        f.tapAt(f.layout().back.center());
        CHECK_EQ(f.title(), f.t(Text::Clicker));
    }
}

TEST(a_cursor_shows_and_owns_its_timing) {
    const Timing shared{{250, Unit::Milliseconds}, {40, Unit::Milliseconds}, 12};
    Fixture f(2);
    f.config().timing = shared;
    f.openCursor(2);
    // Toujours visible, même quand c'est le rythme commun.
    CHECK_EQ(f.row(Text::FollowShared).current, 1);
    CHECK_EQ(f.row(Text::Interval).value, std::string("250 ms"));

    // Changer une valeur suffit : le reste part du rythme commun, qui ne bouge pas.
    f.tap(Text::Interval);
    f.type("900");
    f.confirm();
    CHECK(f.cursor(2).ownTiming);
    CHECK_EQ(f.row(Text::FollowShared).current, 0);
    CHECK(f.cursor(2).timing == (Timing{{900, Unit::Milliseconds}, {40, Unit::Milliseconds}, 12}));
    CHECK(f.config().timing == shared);
    CHECK(!f.cursor(1).ownTiming);
    f.tap(Text::PressDuration);
    f.type("30");
    f.confirm();
    f.tap(Text::ClickCount);
    f.type("8");
    f.confirm();
    CHECK(f.cursor(2).timing == (Timing{{900, Unit::Milliseconds}, {30, Unit::Milliseconds}, 8}));

    // Retour au rythme commun, tel qu'il est maintenant.
    f.config().timing.interval = {70, Unit::Milliseconds};
    f.tap(Text::FollowShared);
    CHECK(!f.cursor(2).ownTiming);
    CHECK_EQ(f.row(Text::Interval).value, std::string("70 ms"));
    f.tap(Text::FollowShared);
    CHECK(f.cursor(2).ownTiming);
    CHECK_EQ(f.cursor(2).timing.interval.ms, 70);

    // Regarder sans rien changer ne détache pas le curseur.
    f.openCursor(1);
    f.tap(Text::Interval);
    f.tapAt(f.layout().back.center());
    CHECK(!f.cursor(1).ownTiming);
    f.tap(Text::Random);
    CHECK(f.cursor(1).ownTiming && f.cursor(1).timing.intervalSpread.on);
    CHECK(!f.config().timing.intervalSpread.on);
}

TEST(random_waits) {
    Fixture f(2);
    // Le rythme commun, depuis la page générale.
    CHECK(!f.has(Text::UpTo));
    f.tap(Text::Random);
    CHECK(f.config().timing.intervalSpread.on);
    CHECK_EQ(f.row(Text::UpTo).value, std::string("200 ms"));  // Le double, comme départ.
    f.tap(Text::UpTo);
    f.type("350");
    f.confirm();
    CHECK_EQ(f.config().timing.intervalSpread.upTo.ms, 350);
    CHECK_EQ(f.config().timing.interval.ms, 100);
    // Une seconde borne plus courte : les deux se remettent dans l'ordre.
    f.tap(Text::UpTo);
    f.type("40");
    f.confirm();
    CHECK_EQ(f.config().timing.interval.ms, 40);
    CHECK_EQ(f.config().timing.intervalSpread.upTo.ms, 100);
    f.tap(Text::Random);
    CHECK(!f.config().timing.intervalSpread.on && !f.has(Text::UpTo));

    // Le délai entre deux curseurs.
    f.openCursor(2);
    f.tap(Text::TriggerLabel, 1);
    f.tap(Text::Random);
    CHECK(f.cursor(2).linkSpread.on);
    CHECK_EQ(f.cursor(2).linkSpread.upTo.ms, 100);
    CHECK(!f.config().timing.intervalSpread.on);
}

TEST(swiping) {
    for (const Language language : kBoth) {
        Fixture f(2, language);
        f.openCursor(2);
        CHECK(f.has(Text::Method));
        CHECK(!f.has(Text::SwipeTime));
        CHECK(f.has(Text::PressDuration));

        f.tap(Text::MotionLabel, 1);
        CHECK(f.cursor(2).swipes());
        CHECK(!f.cursor(1).swipes());
        CHECK(f.has(Text::SwipeNote));
        CHECK(!f.has(Text::Method));         // Un bouton ne sait pas glisser.
        CHECK(!f.has(Text::PressDuration));  // Remplacée par celle du glissement.
        CHECK(f.has(Text::Interval));

        f.tap(Text::SwipeTime);
        f.unit(1);
        f.type("1,5");
        f.confirm();
        CHECK(f.cursor(2).swipeTime == (Duration{1'500, Unit::Seconds}));
        f.tap(Text::SwipeTime);
        f.unit(0);
        f.type("0");
        f.confirm();
        CHECK_EQ(f.cursor(2).swipeTime.ms, kMinSwipeMs);

        CHECK_EQ(f.row(Text::HoldStart).value, f.t(Text::NoHold));
        f.tap(Text::HoldStart);
        f.unit(0);
        f.type("250");
        f.confirm();
        f.tap(Text::HoldEnd);
        f.unit(1);
        f.type("2");
        f.confirm();
        CHECK(f.cursor(2).holdStart == (Duration{250, Unit::Milliseconds}));
        CHECK(f.cursor(2).holdEnd == (Duration{2'000, Unit::Seconds}));

        f.tap(Text::MotionLabel, 0);
        CHECK(!f.cursor(2).swipes());
        CHECK(f.has(Text::Method));
    }
}

TEST(click_method) {
    for (const Language language : kBoth) {
        Fixture f(2, language);
        f.openCursor(2);
        const auto y = [&](Text label) { return f.layout().find(f.t(label))->rect.y; };
        CHECK(y(Text::FollowShared) < y(Text::Interval));
        CHECK(y(Text::Interval) < y(Text::Method));
        CHECK(y(Text::MethodLabel) < y(Text::ScreenCondition));
        CHECK_EQ(f.row(Text::MethodLabel).current, 0);
        CHECK(!f.has(Text::MethodNote));

        f.tap(Text::MethodLabel, 1);
        CHECK(f.cursor(2).method == ClickMethod::Direct);
        CHECK(f.cursor(1).method == ClickMethod::Finger);
        CHECK(f.has(Text::MethodNote));

        // Un style à part, mais rien d'autre de particulier : le résumé reste son rythme.
        f.tapAt(f.layout().back.center());
        const Row row = f.row(Strings(language)(Text::CursorNumber, "2"));
        CHECK_EQ(row.value, std::string("100 ms"));
        CHECK(row.mark->segmented);

        f.openCursor(2);
        f.tap(Text::MethodLabel, 0);
        CHECK(f.cursor(2).method == ClickMethod::Finger);
        CHECK(!f.has(Text::MethodNote));
    }
}

TEST(following_another_cursor) {
    Fixture f(3);
    f.openCursor(3);
    CHECK(!f.has(Text::FollowedCursor));
    f.tap(Text::TriggerLabel, 1);
    CHECK(f.cursor(3).trigger == Trigger::After);
    CHECK_EQ(f.cursor(3).linkedTo, 1);  // Le premier permis.
    CHECK_EQ(f.row(Text::FollowedCursor).options.size(), std::size_t{2});
    f.tap(Text::FollowedCursor, 1);
    CHECK_EQ(f.cursor(3).linkedTo, 2);
    CHECK_EQ(f.row(Text::FollowedCursor).current, 1);

    f.tap(Text::FollowDelay);
    f.unit(1);
    f.type("1,5");
    f.confirm();
    CHECK(f.cursor(3).linkDelay == (Duration{1500, Unit::Seconds}));

    // Un intervalle n'a pas de sens pour un suiveur.
    CHECK(!f.has(Text::Interval));
    CHECK(f.has(Text::PressDuration));
    CHECK(f.has(Text::ClickCount));

    // Le 2 ne peut pas suivre le 3, qui le suit déjà.
    f.openCursor(2);
    f.tap(Text::TriggerLabel, 1);
    CHECK_EQ(f.cursor(2).linkedTo, 1);
    CHECK_EQ(f.row(Text::FollowedCursor).options.size(), std::size_t{1});
    CHECK_EQ(f.row(Text::FollowedCursor).options[0], std::string("1"));
}

TEST(followed_cursor_kept_in_memory_never_makes_a_loop) {
    Fixture f(2);
    f.cursor(2).linkedTo = 1;  // Il suivait le 1 avant de reprendre son rythme.
    f.cursor(1).trigger = Trigger::After;
    f.cursor(1).linkedTo = 2;
    f.openCursor(2);
    CHECK(f.has(Text::NobodyToFollow));
    f.tap(Text::TriggerLabel, 1);
    CHECK(f.cursor(2).trigger == Trigger::Interval);  // Personne d'autre à suivre.
    CHECK(f.config().canLink(1, 2));

    // Avec un troisième curseur, il prend le premier permis.
    f.config().addCursor({});
    CHECK(!f.has(Text::NobodyToFollow));
    f.tap(Text::TriggerLabel, 1);
    CHECK_EQ(f.cursor(2).linkedTo, 3);
    CHECK(f.config().canLink(1, 2));
}

TEST(lone_cursor_cannot_follow_nor_be_deleted) {
    Fixture f;
    f.openCursor(1);
    CHECK(!f.has(Text::DeleteCursor));
    CHECK(f.has(Text::NobodyToFollow));
    f.tap(Text::TriggerLabel, 1);
    CHECK(f.cursor(1).trigger == Trigger::Interval);  // L'affichage et les clics concordent.
    CHECK(!f.has(Text::FollowedCursor));
    CHECK(!f.has(Text::FollowDelay));
}

TEST(color_condition) {
    Fixture f(2);
    f.cursor(2).watch.rgb = 0x123456;
    f.openCursor(2);
    CHECK(!f.has(Text::WatchedColor));
    f.tap(Text::ColorRuleLabel, 2);
    CHECK(f.cursor(2).watch.rule == ScreenRule::IsNot);
    CHECK_EQ(f.row(Text::WatchedColor).value, std::string("#123456"));
    CHECK(f.has(Text::RecheckNote));
    f.tap(Text::TakeColor);
    CHECK_EQ(f.actions.taken, 2);
    CHECK_EQ(f.actions.picked, 0);
    f.tap(Text::PickColor);
    CHECK_EQ(f.actions.picked, 2);
    f.tap(Text::Recheck);
    CHECK(!f.cursor(2).watch.recheck);

    const Point at = f.reveal(f.t(Text::Tolerance));
    const Rect track = f.layout().find(f.t(Text::Tolerance))->control;
    f.tapAt({track.x + track.w * 0.42f, at.y});
    CHECK_EQ(f.cursor(2).watch.tolerance, 42);

    f.tap(Text::WatchedColor);
    CHECK_EQ(f.title(), f.t(Text::WatchedColor));
}

TEST(count_starts_again_while_the_color_is_there) {
    for (const Language language : kBoth) {
        Fixture f(2, language);
        f.cursor(2).watch.rule = ScreenRule::Is;
        f.openCursor(2);
        CHECK(!f.has(Text::AgainWhileThere));  // Sans fin : rien à recommencer.
        f.tap(Text::ClickCount);
        f.type("1");
        f.confirm();
        CHECK_EQ(f.row(Text::ClickCount).value, Strings(language)(Text::AtATime, "1"));
        CHECK_EQ(f.row(Text::AgainWhileThere).current, 1);  // D'office.
        CHECK(f.has(Text::AgainNote));
        f.tap(Text::AgainWhileThere);
        CHECK(!f.cursor(2).watch.again);
        CHECK_EQ(f.row(Text::ClickCount).value, std::string("1"));  // De nouveau un total.
        f.tap(Text::ColorRuleLabel, 2);
        CHECK(f.has(Text::AgainWhileGone) && !f.has(Text::AgainWhileThere));
        f.tap(Text::ColorRuleLabel, 0);
        CHECK(!f.has(Text::AgainWhileGone));
    }
}

TEST(looking_for_a_picture) {
    for (const Language language : kBoth) {
        Fixture f(2, language);
        f.tap(Text::AddImage);  // Le chemin court : un seul bouton.
        CHECK_EQ(f.actions.imagesAdded, 1);

        f.openCursor(2);
        CHECK(!f.has(Text::TargetLabel));
        f.tap(Text::ColorRuleLabel, 1);
        CHECK(f.has(Text::WatchedColor));
        f.tap(Text::TargetLabel, 1);
        CHECK(f.cursor(2).watch.seeksImage());
        CHECK(!f.has(Text::WatchedColor) && !f.has(Text::Likeness));
        CHECK(f.has(Text::NoImageYet));
        f.tap(Text::ChooseImage);
        CHECK_EQ(f.actions.chosen, 2);

        f.cursor(2).watch.image = 1;
        CHECK(!f.has(Text::NoImageYet) && f.has(Text::ImageNote));
        const auto& rows = f.layout().rows;
        const auto shown = std::find_if(rows.begin(), rows.end(), [](const PlacedRow& placed) {
            return placed.row.kind == Row::Kind::Picture;
        });
        CHECK(shown != rows.end() && shown->row.showsClick);
        f.tap(Text::TestWatch);
        CHECK_EQ(f.actions.tested, 2);
        f.actions.chosen = 0;
        f.tap(Text::ChangeImage);
        CHECK_EQ(f.actions.chosen, 2);
        const Point at = f.reveal(f.t(Text::Likeness));
        const Rect track = f.layout().find(f.t(Text::Likeness))->control;
        f.tapAt({track.x + track.w / 2, at.y});
        CHECK_EQ(f.cursor(2).watch.likeness, 75);
        CHECK(f.has(Text::Recheck) && f.has(Text::Settle));  // Communs aux deux.
        f.tap(Text::ColorRuleLabel, 2);
        CHECK(f.has(Text::ImageGoneNote));
        f.tapAt(f.layout().back.center());
        CHECK_EQ(f.row(Strings(language)(Text::CursorNumber, "2")).value, f.t(Text::SummaryImage));
    }
}

TEST(looking_for_a_text) {
    for (const Language language : kBoth) {
        Fixture f(2, language);
        f.tap(Text::AddText);
        CHECK_EQ(f.actions.textsAdded, 1);

        f.openCursor(2);
        f.tap(Text::ColorRuleLabel, 1);
        f.tap(Text::TargetLabel, 2);
        CHECK(f.cursor(2).watch.seeksText());
        CHECK(f.has(Text::NoTextYet) && f.has(Text::ReaderNote) && !f.has(Text::TestWatch));
        f.tap(Text::ChooseText);
        CHECK_EQ(f.actions.chosenText, 2);

        f.cursor(2).watch.text = "Récupérer";
        CHECK(!f.has(Text::NoTextYet) && f.has(Text::TextNote) && f.has(Text::ReaderNote));
        CHECK(!f.has(Text::TextUse));  // Pas de nombre : rien à demander.
        f.actions.chosenText = 0;
        f.tap(Text::ChosenText);
        CHECK_EQ(f.actions.chosenText, 2);
        f.tap(Text::ColorRuleLabel, 2);
        CHECK(f.has(Text::TextGoneNote));
        f.tap(Text::ColorRuleLabel, 1);
        f.tap(Text::TestWatch);
        CHECK_EQ(f.actions.tested, 2);

        f.cursor(2).watch.text = "Or : 1 250";
        CHECK(!f.has(Text::NumberLimit));
        f.tap(Text::TextUse, 1);
        CHECK(f.cursor(2).watch.readsNumber);
        CHECK(f.has(Text::NumberNote) && !f.has(Text::TextNote));
        CHECK_EQ(f.row(f.t(Text::ColorRuleLabel)).options[1], f.t(Text::NumberFrom));
        f.cursor(2).watch.limit = 1250;
        CHECK_EQ(f.row(f.t(Text::NumberLimit)).value,
                 language == Language::French ? "1\u00A0250" : "1,250");
        f.tap(Text::NumberLimit);
        f.type("1000000");
        f.key(menu::NumberPage::kConfirm);
        CHECK_EQ(f.cursor(2).watch.limit, 1'000'000);
        f.tapAt(f.layout().back.center());
        CHECK_EQ(f.row(Strings(language)(Text::CursorNumber, "2")).value, f.t(Text::SummaryNumber));
    }
}

TEST(clicking_before_another) {
    for (const Language language : kBoth) {
        Fixture f(3, language);
        f.openCursor(3);
        CHECK_EQ(f.row(f.t(Text::TriggerLabel)).options.size(), 3u);  // Pas de scénario : pas la case.
        f.tap(Text::TriggerLabel, 2);
        CHECK(f.cursor(3).trigger == Trigger::Before && f.cursor(3).linkedTo == 1);
        CHECK(f.has(Text::BeforeNote) && !f.has(Text::Interval));
        f.tap(Text::PrecededCursor, 1);
        CHECK_EQ(f.cursor(3).linkedTo, 2);
        f.tapAt(f.layout().back.center());
        CHECK_EQ(f.row(Strings(language)(Text::CursorNumber, "3")).value, Strings(language)(Text::SummaryBefore, "2"));
        f.openCursor(2);  // Pas de boucle : le 2 ne peut pas suivre le 3.
        f.tap(Text::TriggerLabel, 1);
        CHECK_EQ(f.cursor(2).linkedTo, 1);
        CHECK_EQ(f.row(f.t(Text::FollowedCursor)).options.size(), 1u);
    }
}

TEST(building_a_scenario) {
    for (const Language language : kBoth) {
        Fixture f(2, language);
        const Strings t(language);
        CHECK(!f.has(Text::OnlyScenarios));
        f.tap(Text::AddScenario);
        CHECK_EQ(f.title(), t(Text::ScenarioNumber, "1"));
        CHECK(f.has(Text::NoCondition) && f.has(Text::NoStep) && !f.has(Text::TestWatch));
        const int id = f.config().scenarios.front().id;
        const auto scenario = [&]() -> Scenario& { return *f.config().findScenario(id); };

        // Si : chaque case mène droit à l'écran.
        const ConditionRef added{0, id, ConditionRef::kNew};
        f.tap(Text::AddCondition, 0);
        CHECK(f.actions.asked == added);
        f.actions.asked = {};
        f.tap(Text::AddCondition, 1);
        CHECK(f.actions.asked == added);
        f.actions.asked = {};
        f.tap(Text::AddCondition, 2);
        CHECK(f.actions.asked == added);
        ScreenCondition text;
        text.rule = ScreenRule::Is;
        text.target = Target::Text;
        text.text = "Récupérer";
        ScreenCondition color;
        color.rule = ScreenRule::Is;
        color.choose(0x3080E0);
        scenario().conditions = {text, color};
        f.tap(Text::MatchLabel, 1);
        CHECK(scenario().match == MatchKind::Any);
        f.tap(Text::TestWatch);
        CHECK_EQ(f.actions.testedScenario, id);

        // Une condition : ce qu'elle cherche, et dans quel sens.
        f.tap(t(Text::Quoted, "Récupérer"));
        CHECK_EQ(f.title(), t(Text::SummaryText));
        f.tap(Text::ConditionRule, 1);
        CHECK(scenario().conditions[0].rule == ScreenRule::IsNot);
        CHECK(!f.has(Text::TextNote) && f.has(Text::ReaderNote));  // Ici, ce n'est pas elle qui clique.
        f.tap(Text::ChosenText);
        CHECK(f.actions.asked == (ConditionRef{0, id, 0}));
        f.tap(Text::TestWatch);
        f.tapAt(f.layout().back.center());
        f.tap(t(Text::SummaryColor));
        CHECK(!f.has(Text::TakeColor) && f.has(Text::SpotNote));
        f.tap(Text::PickColor);
        CHECK(f.actions.asked == (ConditionRef{0, id, 1}));
        f.tap(Text::DeleteCondition);
        f.tap(Text::DeleteCondition);  // Confirmé.
        CHECK_EQ(scenario().conditions.size(), 1u);
        CHECK_EQ(f.title(), t(Text::ScenarioNumber, "1"));

        // Alors : « Cliquer dessus » n'a de sens que s'il y a sur quoi.
        CHECK(f.row(f.t(Text::AddStep)).options.front() != t(Text::StepClickTarget));
        scenario().conditions[0].rule = ScreenRule::Is;
        const auto add = [&](Text kind) {
            const auto options = f.row(f.t(Text::AddStep)).options;
            const auto at = std::find(options.begin(), options.end(), t(kind));
            CHECK(at != options.end());
            f.tap(Text::AddStep, static_cast<int>(at - options.begin()));
        };
        add(Text::StepClickTarget);
        add(Text::StepWait);
        add(Text::StepPlace);
        CHECK_EQ(f.actions.placed, id);
        add(Text::StepText);
        CHECK(f.actions.asked == (ConditionRef{ConditionRef::kNew, id, 0}));
        add(Text::StepImage);
        add(Text::Capture);
        add(Text::StepNotify);
        add(Text::StepStop);
        CHECK_EQ(scenario().steps.size(), 5u);
        add(Text::StepCursor);
        CHECK_EQ(f.title(), t(Text::StepCursor));
        CHECK_EQ(scenario().steps.size(), 5u);  // Rien tant qu'aucun n'est choisi.
        f.tap(t(Text::CursorNumber, "2"));
        CHECK_EQ(scenario().steps.size(), 6u);
        CHECK(scenario().steps.back().cursor == 2 && f.cursor(2).trigger == Trigger::Scenario);
        CHECK(f.cursor(1).trigger == Trigger::Interval);
        f.tap("6. " + t(Text::CursorNumber, "2"));
        f.tap(Text::ClickCount);
        f.type("3");
        f.confirm();
        CHECK_EQ(scenario().steps[5].times, 3);
        CHECK(!f.has(Text::Patience));
        f.cursor(2).watch = text;
        f.tap(Text::Patience);
        f.type("0");
        f.confirm();
        CHECK_EQ(scenario().steps[5].wait.ms, 0);
        f.tap(Text::OrderLabel, 0);
        CHECK(scenario().steps[4].kind == StepKind::Cursor);
        CHECK_EQ(f.title(), "5. " + t(Text::CursorNumber, "2"));  // La page le suit.
        f.tap(Text::OrderLabel, 1);
        f.tap(Text::OrderLabel, 1);  // Déjà le dernier : rien ne bouge.
        CHECK(scenario().steps[5].kind == StepKind::Cursor);
        f.tap(Text::CursorSettings);
        CHECK_EQ(f.title(), t(Text::CursorNumber, "2"));
        CHECK(f.has(Text::TriggerLabel) && !f.has(Text::ClickCount));
        f.tapAt(f.layout().back.center());
        f.tap(Text::DeleteStep);
        f.tap(Text::DeleteStep);  // Confirmé.
        CHECK_EQ(scenario().steps.size(), 5u);
        f.tap(std::string("2. ") + t(Text::StepWait));
        f.tap(Text::StepWait);
        f.type("7");
        f.confirm();
        CHECK_EQ(scenario().steps[1].wait.ms, 7'000);
        f.tapAt(f.layout().back.center());

        // Ensuite.
        f.tap(Text::AgainLabel, 1);
        CHECK(scenario().eachTime);
        CHECK(!f.has(Text::Priority));
        f.config().addScenario();
        f.tap(Text::Priority, 1);
        CHECK_EQ(f.title(), t(Text::ScenarioNumber, "2"));
        f.tap(Text::Priority, 0);
        CHECK_EQ(f.config().numberOfScenario(id), 1);
        f.tapAt(f.layout().back.center());
        CHECK_EQ(f.row(t(Text::ScenarioNumber, "1")).value, t(Text::Quoted, "Récupérer"));
        CHECK_EQ(f.row(t(Text::ScenarioNumber, "2")).value, t(Text::SummaryEmpty));
        CHECK_EQ(f.row(t(Text::CursorNumber, "2")).value, t(Text::SummaryNoScenario));
        f.tap(Text::OnlyScenarios);
        CHECK(f.config().onlyScenarios);
        f.tap(t(Text::ScenarioNumber, "1"));
        f.tap(Text::DeleteScenario);
        f.tap(Text::DeleteScenario);  // Confirmé.
        CHECK_EQ(f.config().scenarios.size(), 1u);
        CHECK(f.has(Text::AddScenario));  // Revenu à la liste.
    }
}

TEST(waiting_after_a_click) {
    for (const Language language : kBoth) {
        Fixture f(2, language);
        f.cursor(2).watch.rule = ScreenRule::Is;
        f.openCursor(2);
        CHECK_EQ(f.row(Text::Settle).value, std::string("500 ms"));  // D'office.
        CHECK(f.has(Text::SettleNote));
        f.tap(Text::Settle);
        f.unit(1);
        f.type("1");
        f.confirm();
        CHECK(f.cursor(2).watch.settle == (Duration{1'000, Unit::Seconds}));
        CHECK(f.cursor(1).watch.settle == (Duration{500, Unit::Milliseconds}));
        f.tap(Text::Recheck);  // Sans revérifier, il n'y a rien à attendre, sauf entre deux séries.
        CHECK(!f.has(Text::Settle));
        f.tap(Text::ClickCount);
        f.type("3");
        f.confirm();
        CHECK(f.has(Text::Settle));
    }
}

TEST(color_condition_needs_a_recent_android) {
    Fixture f(2);
    f.canCapture = false;
    f.cursor(2).watch.rule = ScreenRule::Is;
    f.openCursor(2);
    CHECK(f.has(Text::ColorNeedsNewerAndroid));
    for (const Text label : {Text::ColorRuleLabel, Text::WatchedColor, Text::TakeColor,
                             Text::PickColor, Text::Tolerance, Text::Recheck}) {
        CHECK(!f.has(label));
    }
}

TEST(deleting_takes_two_taps) {
    Fixture f(3);
    f.openCursor(2);
    f.tap(Text::DeleteCursor);
    CHECK_EQ(f.config().cursors.size(), std::size_t{3});
    f.tap(Text::CursorEnabled);  // Toucher autre chose annule.
    f.tap(Text::DeleteCursor);
    CHECK_EQ(f.config().cursors.size(), std::size_t{3});
    f.tap(Text::DeleteCursor);
    CHECK_EQ(f.config().cursors.size(), std::size_t{2});
    CHECK(f.config().find(2) == nullptr);
    CHECK_EQ(f.title(), f.t(Text::Clicker));
}

TEST(pages_close_with_their_cursor) {
    Fixture f(2);
    f.cursor(2).ownTiming = true;
    f.openCursor(2);
    f.tap(Text::Interval);
    f.config().removeCursor(2);
    f.draw();
    CHECK_EQ(f.title(), f.t(Text::Clicker));

    f.config().addCursor({});  // Un nouvel identifiant : la page ne revient pas.
    CHECK_EQ(f.title(), f.t(Text::Clicker));

    f.openCursor(3);
    f.tap(Text::CustomColor);
    CHECK_EQ(f.title(), f.t(Text::CursorTint));
    f.config().removeCursor(3);
    f.tapAt({f.layout().close.x - 5, f.layout().header.center().y});
    CHECK_EQ(f.title(), f.t(Text::Clicker));

    f.openCursor(99);
    CHECK_EQ(f.title(), f.t(Text::Clicker));
}

// --- Couleurs ---------------------------------------------------------------------------------

namespace {

// Les palettes et l'aperçu n'ont pas de libellé : on les trouve par leur genre.
const PlacedRow* ofKind(const Host::Layout& l, Row::Kind kind) {
    for (const PlacedRow& placed : l.rows) {
        if (placed.row.kind == kind) return &placed;
    }
    return nullptr;
}

void slideTo(Fixture& f, Text label, float share) {
    const Point at = f.reveal(f.t(label));
    const Rect track = f.layout().find(f.t(label))->control;
    f.tapAt({track.x + track.w * share, at.y});
}

}  // namespace

TEST(tint_palette_and_custom_color) {
    Fixture f;
    f.openCursor(1);
    f.reveal(f.t(Text::CustomColor));
    {
        const Host::Layout l = f.layout();
        const PlacedRow* palette = ofKind(l, Row::Kind::Palette);
        CHECK_EQ(palette->row.current, 0);
        CHECK_EQ(palette->zones.size(), std::size(kCursorTints));
        f.tapAt(palette->zones[2].center());
    }
    CHECK_EQ(f.cursor(1).tint, kCursorTints[2]);
    CHECK(f.row(Text::CustomColor).value.empty());

    f.tap(Text::CustomColor);
    CHECK_EQ(f.title(), f.t(Text::CursorTint));
    slideTo(f, Text::Hue, 0);
    slideTo(f, Text::Saturation, 1);
    slideTo(f, Text::Brightness, 1);
    CHECK_EQ(f.cursor(1).tint, 0xFF0000u);
    const Host::Layout l = f.layout();
    CHECK(ofKind(l, Row::Kind::Preview)->row.mark.has_value());
    CHECK_EQ(ofKind(l, Row::Kind::Preview)->row.value, std::string("#FF0000"));

    f.tapAt(l.back.center());
    CHECK_EQ(f.row(Text::CustomColor).value, std::string("#FF0000"));
    CHECK_EQ(ofKind(f.layout(), Row::Kind::Palette)->row.current, -1);
}

TEST(sliders_remember_what_a_grey_forgets) {
    Fixture f;
    f.cursor(1).tint = 0x22C55E;
    f.openCursor(1);
    f.tap(Text::CustomColor);
    const std::string hue = f.row(Text::Hue).value;
    slideTo(f, Text::Saturation, 0);
    CHECK_EQ(f.row(Text::Hue).value, hue);
    slideTo(f, Text::Brightness, 0);
    CHECK_EQ(f.cursor(1).tint, 0x010101u);  // 0 voudrait dire « style d'origine ».
    CHECK_EQ(f.row(Text::Hue).value, hue);
    CHECK_EQ(f.row(Text::Brightness).value, std::string("0 %"));
    slideTo(f, Text::Brightness, 1);
    slideTo(f, Text::Saturation, 1);
    CHECK_EQ(f.row(Text::Hue).value, hue);
    CHECK(f.cursor(1).tint != 0xFFFFFF);
}

TEST(watched_color_can_be_black) {
    Fixture f;
    f.cursor(1).watch = {ScreenRule::Is, 0xFFFFFF, 10, true};
    f.openCursor(1);
    f.tap(Text::WatchedColor);
    const Host::Layout l = f.layout();
    CHECK(!ofKind(l, Row::Kind::Preview)->row.mark.has_value());
    CHECK(!ofKind(l, Row::Kind::Palette)->row.zeroIsOriginal);
    f.tapAt(ofKind(l, Row::Kind::Palette)->zones[0].center());
    CHECK_EQ(f.cursor(1).watch.rgb, 0u);
    CHECK_EQ(f.cursor(1).tint, 0u);
    // Une couleur lue à l'écran entre-temps met les curseurs glissants à jour.
    f.cursor(1).watch.rgb = 0x0000FF;
    CHECK_EQ(f.row(Text::Hue).value, std::string("240°"));
}

TEST(color_conversions) {
    CHECK_EQ(menu::toRgb({0, 0, 100}), 0xFFFFFFu);
    CHECK_EQ(menu::toRgb({120, 100, 100}), 0x00FF00u);
    CHECK_EQ(menu::toRgb({240, 100, 100}), 0x0000FFu);
    CHECK_EQ(menu::toRgb({60, 100, 50}), 0x808000u);
    CHECK_EQ(menu::toHsv(0xFF00FF, {}).hue, 300);
    for (const std::uint32_t rgb : kCursorTints) {
        const std::uint32_t back = menu::toRgb(menu::toHsv(rgb, {}));
        for (int shift = 0; shift < 24; shift += 8) {
            const int a = static_cast<int>(rgb >> shift & 0xFF);
            const int b = static_cast<int>(back >> shift & 0xFF);
            CHECK(std::abs(a - b) <= 4);
        }
    }
}

// --- Hôte -------------------------------------------------------------------------------------

TEST(closing) {
    Fixture f;
    f.tapAt(f.layout().close.center());
    CHECK_EQ(f.actions.closed, 1);
    f.tapAt({5, 5});
    CHECK_EQ(f.actions.closed, 2);
    // Toucher la carte, ou glisser depuis l'extérieur, ne ferme rien.
    f.tapAt(f.layout().header.center());
    f.drag({5, 5}, {5, 500});
    CHECK_EQ(f.actions.closed, 2);
    CHECK_EQ(f.actions.applied, 0);
}

TEST(scrolling_stays_in_bounds_and_never_taps) {
    Fixture f(12);
    const float top = f.layout().rows.front().rect.y;
    CHECK(f.layout().maxScroll > 0);
    f.scrollBy(100);
    CHECK_EQ(f.layout().rows.front().rect.y, top - 300);
    f.scrollBy(-5000);
    CHECK_EQ(f.layout().rows.front().rect.y, top);
    f.scrollBy(5000);
    const Host::Layout l = f.layout();
    CHECK_EQ(l.rows.front().rect.y, top - l.maxScroll);
    CHECK(l.rows.back().rect.bottom() <= l.viewport.bottom() + 1);
    CHECK_EQ(f.title(), f.t(Text::Clicker));
    CHECK_EQ(f.actions.applied, 0);
    // Moins de lignes : le défilement revient dans ses bornes.
    f.config().cursors.resize(1);
    CHECK(f.layout().rows.back().rect.bottom() >= f.layout().viewport.bottom() - 1);
}

TEST(scroll_is_kept_when_coming_back) {
    Fixture f(12);
    f.scrollBy(200);
    const float y = f.layout().rows.front().rect.y;
    f.tap("Curseur 4");
    CHECK_EQ(f.title(), std::string("Curseur 4"));
    f.tapAt(f.layout().back.center());
    CHECK_EQ(f.layout().rows.front().rect.y, y);
}

TEST(vertical_drag_on_a_slider_scrolls) {
    Fixture f(8);
    f.metrics = {{1080, 1300}, 3, 1};  // Trop court pour toute la page.
    f.openGeneral();
    const Point at = f.reveal(f.t(Text::PanelOpacity));
    const float before = f.layout().rows.front().rect.y;
    f.drag(at, at + Point{10, 400});
    CHECK_EQ(f.config().panelOpacity, 100);
    CHECK_EQ(f.actions.applied, 0);
    CHECK(f.layout().rows.front().rect.y > before);
}

TEST(sliding_off_a_row_cancels_the_tap) {
    Fixture f;
    const Point at = f.reveal(f.t(Text::Interval));
    f.touch(TouchAction::Down, at);
    f.touch(TouchAction::Cancel, at);
    CHECK_EQ(f.title(), f.t(Text::Clicker));
    f.drag(at, at + Point{0, 200});
    CHECK_EQ(f.title(), f.t(Text::Clicker));
}

TEST(only_animations_ask_for_another_frame) {
    Fixture f(12);
    f.animate = true;
    CHECK(!f.draw());
    CHECK(!f.draw());

    f.openCursor(1);
    CHECK(!f.draw());  // Les interrupteurs s'ouvrent dans leur position.
    f.tap(Text::FollowShared);
    CHECK(f.draw());
    int frames = 0;
    while (f.draw() && frames < 200) ++frames;
    CHECK(frames > 3 && frames < 120);
    CHECK(!f.draw());

    f.animate = false;
    f.tap(Text::FollowShared);
    CHECK(!f.draw());
}

TEST(a_flick_glides_then_stops) {
    Fixture f(20);
    f.animate = true;
    f.draw();
    Point finger = f.layout().viewport.center();
    f.touch(TouchAction::Down, finger);
    for (int i = 0; i < 6; ++i) {
        finger.y -= 40;
        f.touch(TouchAction::Move, finger);
        f.draw();
    }
    f.touch(TouchAction::Up, finger);
    const float released = f.layout().rows.front().rect.y;
    int frames = 0;
    while (f.draw() && frames < 400) ++frames;
    CHECK(frames > 5 && frames < 300);
    CHECK(f.layout().rows.front().rect.y < released - 100);

    // Un doigt qui s'arrête avant de se lever ne lance rien, et ne fait pas redessiner sans fin.
    finger = f.layout().viewport.center();
    f.touch(TouchAction::Down, finger);
    for (int i = 0; i < 6; ++i) {
        finger.y += 40;
        f.touch(TouchAction::Move, finger);
        f.draw();
    }
    frames = 0;
    while (f.draw() && frames < 400) ++frames;
    CHECK(frames < 60);
    const float held = f.layout().rows.front().rect.y;
    f.touch(TouchAction::Up, finger);
    f.draw();
    CHECK_EQ(f.layout().rows.front().rect.y, held);
}

TEST(growing_page_keeps_the_card_in_place) {
    Fixture f(2);
    f.metrics = {{1600, 3200}, 2, 1};  // Assez haut pour la page agrandie.
    f.openCursor(2);
    const Rect before = f.layout().card;
    f.tap(Text::Random);  // Ajoute une ligne.
    const Rect after = f.layout().card;
    CHECK_EQ(after.y, before.y);
    CHECK(after.h > before.h);
}

namespace {

struct Screen {
    const char* name;
    Size dp;
    float density;
};

constexpr Screen kScreens[] = {
    {"320x480", {320, 480}, 1.5f},       {"480x320", {480, 320}, 1.5f},
    {"360x640", {360, 640}, 3.f},        {"360x803", {360, 802.67f}, 3.f},
    {"803x360", {802.67f, 360}, 3.f},    {"640x360", {640, 360}, 2.f},
    {"411x914", {411.4f, 914.3f}, 2.625f}, {"800x1280", {800, 1280}, 2.f},
    {"1280x800", {1280, 800}, 2.f},
};

bool inside(Rect inner, Rect outer) {
    return inner.x >= outer.x - 0.5f && inner.y >= outer.y - 0.5f &&
           inner.right() <= outer.right() + 0.5f && inner.bottom() <= outer.bottom() + 0.5f;
}

// Zones dans la carte, carte dans l'écran, zones assez grandes, et rien de peint à côté.
void checkScreen(Fixture& f, const std::string& where) {
    const Host::Layout l = f.layout();
    const float smallest = 40 * f.metrics.density - 1;
    const auto expect = [&](bool ok, const char* what) {
        if (!ok) helix::testing::fail(__FILE__, __LINE__, where + " : " + what);
    };
    expect(inside(l.card, {0, 0, f.metrics.size.w, f.metrics.size.h}), "carte hors de l'écran");
    expect(inside(l.viewport, l.card), "contenu hors de la carte");
    std::vector<Rect> zones{l.close};
    if (l.back.w > 0) zones.push_back(l.back);
    for (const auto& zone : l.bodyZones) zones.push_back(zone.rect);
    for (const Rect& zone : zones) expect(inside(zone, l.card), "zone hors de la carte");
    for (const PlacedRow& placed : l.rows) {
        for (const Rect& zone : placed.zones) {
            zones.push_back(zone);
            expect(zone.x >= l.card.x && zone.right() <= l.card.right(), "ligne trop large");
        }
        if (placed.control.w > 0) {
            expect(placed.control.x >= l.card.x && placed.control.right() <= l.card.right(),
                   "commande trop large");
        }
    }
    for (const Rect& zone : zones) {
        expect(zone.w >= smallest && zone.h >= smallest, "zone trop petite");
    }

    // Peindre est lent sans optimisation : seulement avec les textes les plus larges.
    if (f.metrics.fontScale < 2) return;
    f.draw();
    const int width = static_cast<int>(f.metrics.size.w);
    const std::uint32_t veil = f.pixels[0];
    bool clean = true;
    for (std::size_t i = 0; i < f.pixels.size(); ++i) {
        const Point p{static_cast<float>(static_cast<int>(i) % width) + 0.5f,
                      static_cast<float>(static_cast<int>(i) / width) + 0.5f};
        if (f.pixels[i] != veil && !l.card.contains(p)) clean = false;
    }
    expect(clean, "dessin hors de la carte");
}

}  // namespace

TEST(every_page_fits_every_screen) {
    for (const Screen& screen : kScreens) {
        for (const Language language : kBoth) {
            for (const float fontScale : {0.85f, 1.f, 2.f}) {
                Fixture f(12, language);
                f.metrics = {{std::round(screen.dp.w * screen.density),
                              std::round(screen.dp.h * screen.density)},
                             screen.density,
                             fontScale};
                f.cursor(1).trigger = Trigger::After;
                f.cursor(1).linkedTo = 7;
                f.cursor(1).ownTiming = true;
                f.cursor(1).watch.rule = ScreenRule::IsNot;
                f.cursor(1).method = ClickMethod::Direct;
                f.config().pauseOnTouch = true;
                f.config().resumeAfter = {kMaxDurationMs, Unit::Milliseconds};
                f.config().timing.interval = {kMaxDurationMs, Unit::Milliseconds};
                const std::string where = std::string(screen.name) + " x" +
                                          std::to_string(fontScale).substr(0, 4) + " " +
                                          (language == Language::French ? "fr " : "en ");
                f.config().recording.sound = Sound::Apps;
                checkScreen(f, where + "autoclick");
                f.reveal(f.t(Text::ResumeAfter));
                checkScreen(f, where + "votre doigt");
                f.openGeneral();
                f.update->beginSearch();
                f.update->searchFailed();
                checkScreen(f, where + "générale");
                f.reveal(f.t(Text::CheckUpdates));
                checkScreen(f, where + "mises à jour");
                f.openGeneral();
                f.tap(Text::Capture);
                checkScreen(f, where + "capture");
                f.openGeneral();
                f.tap(Text::Recorder);
                checkScreen(f, where + "vidéo");
                f.reveal(f.t(Text::SoundLabel), 2);
                checkScreen(f, where + "vidéo, son");
                Scenario& scenario = *f.config().addScenario();
                const int scenarioId = scenario.id;
                scenario.conditions.resize(2);
                scenario.conditions[0].rule = scenario.conditions[1].rule = ScreenRule::Is;
                scenario.conditions[0].target = Target::Text;
                scenario.conditions[0].text = "Récupérer tout de suite toutes les récompenses";
                for (const StepKind kind : {StepKind::ClickTarget, StepKind::Wait, StepKind::Cursor}) {
                    f.config().addStep(scenarioId, {kind, 2, kMaxClickLimit, {kMaxDurationMs, Unit::Milliseconds}});
                }
                f.config().addScenario();
                f.openClicker();
                f.reveal(f.t(Text::AddScenario));
                checkScreen(f, where + "scénarios");
                f.host.push(std::make_unique<menu::ScenarioPage>(f.host, f.actions, scenarioId));
                checkScreen(f, where + "scénario");
                f.reveal(f.t(Text::AddStep));
                checkScreen(f, where + "scénario, actions");
                f.reveal(f.t(Text::Priority));
                checkScreen(f, where + "scénario, ensuite");
                f.host.push(std::make_unique<menu::ConditionPage>(f.host, f.actions, ConditionRef{0, scenarioId, 1}));
                checkScreen(f, where + "scénario, couleur");
                f.host.push(std::make_unique<menu::StepPage>(f.host, f.actions, scenarioId, 2));
                checkScreen(f, where + "scénario, action");
                f.reveal(f.t(Text::OrderLabel));
                checkScreen(f, where + "scénario, ordre");
                f.openClicker();
                f.tap(Text::Interval);
                checkScreen(f, where + "clavier");
                f.openClicker();
                f.tap(Text::ClickCount);
                checkScreen(f, where + "nombre");
                f.openCursor(1);
                checkScreen(f, where + "curseur");
                f.scrollBy(300);
                checkScreen(f, where + "curseur, défilé");
                f.reveal(f.t(Text::MethodLabel), 1);
                checkScreen(f, where + "façon de cliquer");
                f.cursor(1).watch.target = Target::Image;
                f.cursor(1).watch.image = 1;
                f.reveal(f.t(Text::TestWatch));
                checkScreen(f, where + "image");
                f.reveal(f.t(Text::Likeness));
                checkScreen(f, where + "image, ressemblance");
                f.cursor(1).watch.target = Target::Text;
                f.reveal(f.t(Text::ChooseText));
                checkScreen(f, where + "aucun texte");
                f.cursor(1).watch.text = "Récupérer tout de suite 1 250 pièces d'or";
                f.cursor(1).watch.readsNumber = true;
                f.cursor(1).watch.limit = kMaxNumber;
                f.reveal(f.t(Text::NumberLimit));
                checkScreen(f, where + "nombre");
                f.reveal(f.t(Text::TestWatch));
                checkScreen(f, where + "nombre, essai");
                f.tap(Text::CustomColor);
                checkScreen(f, where + "teinte");
                f.app = AppInfo{"com.jeu", "Un jeu au nom vraiment très long, comme il y en a"};
                f.config().addGeneral();
                f.config().enableApp(*f.app);
                f.openClicker();
                f.tap(Text::Configuration);
                checkScreen(f, where + "configs");
                f.tap(f.app->label);
                checkScreen(f, where + "config d'une appli");
                f.openCursor(1);
                f.tap(Text::DeleteCursor);
                checkScreen(f, where + "suppression");
            }
        }
    }
}

TEST(tiny_windows_do_not_break) {
    for (const Size size : {Size{1, 1}, Size{30, 30}, Size{400, 60}, Size{60, 400}}) {
        Fixture f(3);
        f.metrics = {size, 3, 1};
        f.draw();
        f.openCursor(2);
        f.draw();
        f.tapAt({size.w / 2, size.h / 2});
        const UiState s = f.state();
        f.host.push(std::make_unique<NumberPage>(
            f.host, s.strings,
            menu::NumberSpec{Text::ClickCount, Text::HintCount, {}, {}, 10, {}}));
        f.draw();
    }
    CHECK(true);  // Arrivé ici sans blocage ni plantage.
}

// --- Façade -----------------------------------------------------------------------------------

TEST(menu_view_opens_on_the_right_page) {
    Fixture f(2);  // Son hôte sert de repère : même état, mêmes zones.
    f.metrics = {{1080, 4200}, 3, 1};  // Tout tient sans défiler, dans l'un comme dans l'autre.
    MenuView view(f.text, f.actions);
    const auto tap = [&](Point at) {
        for (const TouchAction action : {TouchAction::Down, TouchAction::Up}) {
            const UiState s = f.state();
            view.touch({action, at, at}, f.metrics, s);
        }
    };
    view.openCursor(2);
    f.openCursor(2);
    tap(f.reveal(f.t(Text::CursorEnabled)));
    CHECK(!f.cursor(2).enabled);

    view.openTool(Tool::Clicker);
    f.openClicker();
    tap(f.reveal(f.t(Text::PauseOnTouch)));
    CHECK(f.config().pauseOnTouch);

    view.open();
    f.openGeneral();
    tap(f.reveal(f.t(Text::PanelSize), 0));
    CHECK_EQ(f.config().panelSize, 0);
    tap(f.layout().close.center());
    CHECK_EQ(f.actions.closed, 1);
}

HELIX_TEST_MAIN()
