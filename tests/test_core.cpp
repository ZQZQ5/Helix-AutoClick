// Tests des données : durées, configuration, fichier de sauvegarde, textes.

#include <cmath>
#include <cstdio>
#include <fstream>
#include <set>
#include <string>

#include "core/config_store.h"
#include "core/pauses.h"
#include "core/video_plan.h"
#include "i18n/strings.h"
#include "support/check.h"

using namespace helix;

namespace {

bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

// Curseurs 1 à `count`, tous à leur rythme.
Config withCursors(int count) {
    Config config;
    while (static_cast<int>(config.cursors.size()) < count) config.addCursor({0.5f, 0.5f});
    return config;
}

void follow(Config& config, int id, int leader) {
    config.find(id)->trigger = Trigger::After;
    config.find(id)->linkedTo = leader;
}

bool followsNobody(const Cursor& cursor) {
    return cursor.trigger == Trigger::Interval && cursor.linkedTo == 0;
}

// Ce que le reste de l'appli tient pour acquis, quel que soit le fichier lu.
void checkSound(const Config& config) {
    CHECK(!config.cursors.empty() && config.cursors.size() <= kMaxCursors);
    std::set<int> ids;
    for (const Cursor& cursor : config.cursors) {
        CHECK(cursor.id > 0 && cursor.id < config.nextCursorId);
        CHECK(ids.insert(cursor.id).second);
        CHECK(followsNobody(cursor) || config.canLink(cursor.id, cursor.linkedTo));
        CHECK(cursor.position.x >= 0 && cursor.position.x <= 1);
        CHECK(cursor.position.y >= 0 && cursor.position.y <= 1);
        CHECK(cursor.watch.tolerance >= 0 && cursor.watch.tolerance <= 100);
        CHECK(cursor.watch.rgb <= 0xFFFFFF && cursor.tint <= 0xFFFFFF);
        CHECK(cursor.timing.press.ms >= 0 && cursor.timing.press.ms <= kMaxPressMs);
    }
}

Config read(const std::string& text) {
    const Config config = deserialize(text, Config{});
    checkSound(config);
    return config;
}

// Une configuration où chaque réglage s'écarte de sa valeur par défaut.
Config richConfig() {
    Config config = withCursors(4);
    config.removeCursor(2);  // Un trou dans les identifiants.
    config.language = Language::English;
    config.timing = {{5'400'000, Unit::Hours}, {250, Unit::Milliseconds}, 500,
                     {true, {7'200'000, Unit::Hours}}};
    config.pauseOnTouch = true;
    config.checkUpdates = false;
    config.dismissedUpdate = {1, 12, 3};
    Scenario& scenario = *config.addScenario();
    scenario.match = MatchKind::Any;
    scenario.eachTime = true;
    scenario.rest = {120'000, Unit::Minutes};
    scenario.limit = 12;
    scenario.conditions.resize(2);
    scenario.conditions[0].rule = ScreenRule::IsNot;
    scenario.conditions[0].target = Target::Text;
    scenario.conditions[0].text = "[scenario] = « Fermer »";
    scenario.conditions[1].rule = ScreenRule::Is;
    scenario.conditions[1].choose(0x123456);
    scenario.conditions[1].spot = {0.25f, 0.75f};
    for (const StepKind kind : {StepKind::ClickTarget, StepKind::Wait, StepKind::Screenshot,
                                StepKind::Notify, StepKind::Stop}) {
        config.addStep(scenario.id, {kind, 0, 3, {2'500, Unit::Seconds}});
    }
    config.addStep(scenario.id, {StepKind::Cursor, 3, 5, {0, Unit::Seconds}});
    config.addScenario()->enabled = false;
    config.onlyScenarios = true;
    config.resumeAfter = {4'000, Unit::Milliseconds};
    config.panelSize = 2;
    config.cursorSize = 0;
    config.panelOpacity = 60;
    config.panelOnRight = false;
    config.panelY = 0.9f;
    config.overlayVisible = true;
    config.compact = true;
    config.keepAwake = true;
    config.tools = {false, false, false};
    config.recording = {0, false, Sound::Microphone};
    config.captureQuality = 65;

    Cursor& cursor = config.cursors[1];
    cursor.position = {0.25f, 0.75f};
    cursor.enabled = false;
    cursor.ownTiming = true;
    cursor.timing = {{1'500, Unit::Seconds}, {2'000, Unit::Seconds}, kMaxClickLimit};
    cursor.trigger = Trigger::After;
    cursor.linkedTo = 4;
    cursor.linkDelay = {90'000, Unit::Minutes};
    cursor.linkSpread = {true, {120'000, Unit::Minutes}};
    cursor.watch = {ScreenRule::IsNot, 0x0A0B0C, 35, false, true, false, {1'500, Unit::Seconds}};
    cursor.watch.target = Target::Image;
    cursor.watch.image = 7;
    cursor.watch.likeness = 83;
    cursor.watch.clickAt = {0.25f, 0.75f};
    cursor.watch.text = "Récupérer = 1 250 [ok]";
    cursor.watch.readsNumber = true;
    cursor.watch.limit = 123'456'789'012;
    cursor.watch.zone = {0.1f, 0.2f, 0.3f, 0.05f};
    config.nextImage = 9;
    cursor.method = ClickMethod::Direct;
    cursor.motion = Motion::Swipe;
    cursor.swipeBy = {-0.125f, 0.5f};
    cursor.swipeTime = {2'000, Unit::Seconds};
    cursor.holdStart = {700, Unit::Milliseconds};
    cursor.holdEnd = {1'000, Unit::Seconds};
    cursor.tint = 0xFF8800;
    return config;
}

}  // namespace

// --- Durées --------------------------------------------------------------------------------

TEST(durationsReadAsTyped) {
    CHECK_EQ(formatNumber({75, Unit::Milliseconds}, ','), "75");
    CHECK_EQ(formatNumber({1'500, Unit::Seconds}, ','), "1,5");
    CHECK_EQ(formatNumber({1'500, Unit::Seconds}, '.'), "1.5");
    CHECK_EQ(formatNumber({90'000, Unit::Seconds}, ','), "90");
    CHECK_EQ(formatNumber({10'800'000, Unit::Hours}, ','), "3");
    CHECK_EQ(formatNumber({3'599'999, Unit::Hours}, ','), "1");  // 0,9999997 s'arrondit.

    CHECK_EQ(parseDuration("", Unit::Seconds).ms, 0);
    CHECK_EQ(parseDuration("0", Unit::Milliseconds).ms, 0);
    CHECK_EQ(parseDuration(",", Unit::Seconds).ms, 0);
    CHECK_EQ(parseDuration("1,5", Unit::Seconds).ms, 1'500);
    CHECK_EQ(parseDuration("1.5", Unit::Seconds).ms, 1'500);
    CHECK_EQ(parseDuration(",5", Unit::Seconds).ms, 500);
    CHECK_EQ(parseDuration("2,", Unit::Seconds).ms, 2'000);
    CHECK_EQ(parseDuration("0,25", Unit::Hours).ms, 900'000);
    CHECK(parseDuration("7", Unit::Minutes) == (Duration{420'000, Unit::Minutes}));
}

TEST(durationsStayWithinTheMaximum) {
    CHECK_EQ(parseDuration("999999", Unit::Hours).ms, 3'599'996'400'000LL);
    CHECK_EQ(parseDuration("99999999999999999999999", Unit::Hours).ms, kMaxDurationMs);
    CHECK_EQ(parseDuration("99999999999999999999999,999", Unit::Milliseconds).ms, kMaxDurationMs);
}

TEST(everyTypableDurationSurvivesARoundTrip) {
    for (const Unit unit : {Unit::Seconds, Unit::Minutes, Unit::Hours}) {
        for (const int whole : {0, 7, 59, 100'000, 999'999}) {
            for (int thousandths = 0; thousandths < 1000; ++thousandths) {
                std::string typed = std::to_string(whole);
                if (thousandths > 0) {
                    typed += ',' + std::to_string(1000 + thousandths).substr(1);
                    typed.erase(typed.find_last_not_of('0') + 1);
                }
                CHECK_EQ(formatNumber(parseDuration(typed, unit), ','), typed);
            }
        }
    }
    for (const char* typed : {"0", "1", "100", "999999"}) {
        CHECK_EQ(formatNumber(parseDuration(typed, Unit::Milliseconds), ','), typed);
    }
}

// --- Curseurs ------------------------------------------------------------------------------

TEST(addingCursorsStopsAtTheMaximum) {
    Config config;
    const Cursor* added = config.addCursor({0.2f, 0.8f});
    CHECK(added && added->id == 2 && added->position.x == 0.2f && added->position.y == 0.8f);
    CHECK(added && !added->customised() && added->enabled);
    while (config.cursors.size() < kMaxCursors) CHECK(config.addCursor({}) != nullptr);
    CHECK(config.addCursor({}) == nullptr);
    CHECK_EQ(config.cursors.size(), kMaxCursors);
    checkSound(config);
}

TEST(numbersFollowTheOrderAndIdsAreNotReused) {
    Config config = withCursors(3);
    CHECK_EQ(config.numberOf(3), 3);
    CHECK(config.removeCursor(3));
    CHECK(config.removeCursor(1));
    CHECK_EQ(config.numberOf(2), 1);
    CHECK_EQ(config.numberOf(1), 0);
    CHECK(config.find(1) == nullptr);
    CHECK_EQ(config.addCursor({})->id, 4);
}

TEST(removingACursorFreesItsFollowers) {
    Config config = withCursors(4);
    follow(config, 2, 1);
    follow(config, 3, 1);
    follow(config, 4, 3);
    CHECK(!config.removeCursor(9));
    CHECK(config.removeCursor(1));
    CHECK(followsNobody(*config.find(2)));
    CHECK(followsNobody(*config.find(3)));
    CHECK(config.find(4)->trigger == Trigger::After && config.find(4)->linkedTo == 3);

    CHECK(config.removeCursor(2) && config.removeCursor(3));
    CHECK(!config.removeCursor(4));  // Le dernier reste.
    CHECK_EQ(config.cursors.size(), 1u);
}

TEST(followingNeverMakesALoop) {
    Config config = withCursors(4);
    CHECK(!config.canLink(1, 1));
    CHECK(!config.canLink(1, 9) && !config.canLink(9, 1) && !config.canLink(1, 0));
    CHECK(config.canLink(1, 2) && config.canLink(2, 1));

    follow(config, 2, 1);
    follow(config, 3, 2);
    CHECK(!config.canLink(1, 2));  // Directe.
    CHECK(!config.canLink(1, 3));  // Par l'intermédiaire de 2.
    CHECK(config.canLink(4, 3) && config.canLink(3, 1) && config.canLink(1, 4));

    config.find(3)->trigger = Trigger::Interval;  // Un ancien choix ne compte plus.
    CHECK(config.canLink(1, 3));
    // « Avant » et « après » se mélangent : la boucle se cherche à travers les deux.
    config.find(3)->trigger = Trigger::Before;
    CHECK(!config.canLink(1, 3));
}

TEST(followingSurvivesDamagedData) {
    Config config = withCursors(4);
    follow(config, 1, 2);
    follow(config, 2, 3);
    follow(config, 3, 1);
    CHECK(!config.canLink(1, 2));
    CHECK(config.canLink(4, 1));  // Boucle sans 4 : la réponse arrive quand même.
    follow(config, 3, 77);
    CHECK(config.canLink(4, 1));
}

// --- Sauvegarde ----------------------------------------------------------------------------

TEST(everySettingSurvivesARoundTrip) {
    // Compare tout d'un coup : un réglage ajouté à richConfig() mais oublié dans
    // config_store.cpp fait échouer ce test.
    const Config config = richConfig();
    CHECK(read(serialize(config)) == config);
    CHECK(!(config == withCursors(3)));
    CHECK(read(serialize(Config{})) == Config{});
}

TEST(colorsFromOlderFilesAreKept) {
    const std::string cursor = "version=2\n[cursor]\nid=1\ncolor_rule=1\n";
    CHECK(read(cursor + "color=6B84FF\n").cursors[0].watch.chosen);
    CHECK(!read(cursor + "color=000000\n").cursors[0].watch.chosen);  // Le noir par défaut.
    CHECK(read(cursor + "color=000000\ncolor_chosen=1\n").cursors[0].watch.chosen);
}

TEST(theFileIsReadable) {
    const std::string text = serialize(richConfig());
    CHECK(text.starts_with("version=2\n"));
    CHECK(text.find("\n[cursor]\nid=1\n") != std::string::npos);
    CHECK(text.find("\ninterval_ms=5400000\ninterval_unit=3\n") != std::string::npos);
    CHECK(text.find("\npanel_y=9000\n") != std::string::npos);
    CHECK(text.find("\ncolor=0A0B0C\n") != std::string::npos);
    CHECK(text.find("\ntint=FF8800\n") != std::string::npos);
}

TEST(settingsSurviveRestart) {
    const std::string path = "test_core.settings.txt";
    std::remove(path.c_str());
    Config defaults;
    defaults.language = Language::English;
    CHECK(loadConfig(path, defaults).language == Language::English);

    CHECK(saveConfig(Config{}, path));
    CHECK(saveConfig(richConfig(), path));  // Remplace un fichier existant.
    CHECK(!std::ifstream(path + ".tmp"));
    CHECK_EQ(serialize(loadConfig(path, defaults)), serialize(richConfig()));
    std::remove(path.c_str());
    CHECK(!saveConfig(Config{}, "dossier_absent/settings.txt"));
}

TEST(version1SettingsSurviveTheUpdate) {
    Config defaults;
    defaults.language = Language::English;
    const Config r = deserialize(
        "interval_ms=5400000\ninterval_unit=3\npress_ms=250\npress_unit=0\nclick_limit=500\n"
        "panel_size=2\ntarget_size=0\npanel_opacity=60\ntarget_x=2500\ntarget_y=7500\n"
        "panel_right=0\npanel_y=9000\noverlay_visible=1\ncompact=1\n",
        defaults);
    checkSound(r);
    CHECK(r.timing == (Timing{{5'400'000, Unit::Hours}, {250, Unit::Milliseconds}, 500}));
    CHECK(r.panelSize == 2 && r.cursorSize == 0 && r.panelOpacity == 60);
    CHECK(!r.panelOnRight && near(r.panelY, 0.9f) && r.overlayVisible && r.compact);
    CHECK(r.language == Language::English);  // Absente de la version 1.
    CHECK_EQ(r.cursors.size(), 1u);
    CHECK(near(r.cursors[0].position.x, 0.25f) && near(r.cursors[0].position.y, 0.75f));
    CHECK(!r.cursors[0].customised());

    CHECK_EQ(read("click_limit=1000000000\n").timing.clickLimit, kMaxClickLimit);
    CHECK_EQ(serialize(read(serialize(r))), serialize(r));  // Devient une version 2 normale.
}

// Une config où chaque case se reconnaît à son intervalle.
void setInterval(Config& config, int ms) { config.timing.interval = {ms, Unit::Milliseconds}; }

TEST(everyConfigKeepsItsOwnSetup) {
    Config config;
    config.language = Language::English;
    setInterval(config, 10);
    CHECK(config.addGeneral());  // La 2, copie de la 1, devient la config choisie.
    CHECK_EQ(config.generalProfile, config.activeProfile);
    CHECK_EQ(config.timing.interval.ms, 10);
    setInterval(config, 20);
    config.addCursor({0.1f, 0.2f});

    CHECK(config.enableApp({"com.jeu", "Mon jeu"}));
    CHECK_EQ(config.timing.interval.ms, 20);  // Rien ne change tant qu'on ne l'active pas.
    config.activate(config.profileFor("com.jeu"));
    CHECK_EQ(config.cursors.size(), 2u);
    setInterval(config, 30);
    CHECK(config.removeCursor(1));

    const std::vector<int> generals = config.generalProfiles();
    CHECK_EQ(generals.size(), 2u);
    config.activate(generals[0]);
    CHECK_EQ(config.timing.interval.ms, 10);
    CHECK_EQ(config.cursors.size(), 1u);
    config.activate(config.profileFor("com.autre"));
    CHECK_EQ(config.timing.interval.ms, 20);
    CHECK_EQ(config.cursors.size(), 2u);
    config.activate(config.profileFor("com.jeu"));
    CHECK_EQ(config.timing.interval.ms, 30);
    CHECK_EQ(config.cursors.size(), 1u);
    config.activate(999);
    CHECK_EQ(config.timing.interval.ms, 30);
    CHECK(config.language == Language::English);  // Commun à toutes.

    CHECK(read(serialize(config)) == config);
    config.activate(generals[0]);
    CHECK(read(serialize(config)) == config);
}

TEST(anAppConfigCanSleep) {
    Config config;
    CHECK(!config.hasAppProfiles());
    CHECK(!config.enableApp({"", "Accueil"}));
    config.enableApp({"com.jeu", "Game"});
    const int own = config.profileFor("com.jeu");
    CHECK(own != config.generalProfile);
    config.findProfile(own)->on = false;
    CHECK_EQ(config.profileFor("com.jeu"), config.generalProfile);
    CHECK(!config.hasAppProfiles());
    config.enableApp({"com.jeu", "Jeu"});  // La même se réveille, sous son nouveau nom.
    CHECK_EQ(config.profileFor("com.jeu"), own);
    CHECK_EQ(config.findProfile(own)->app.label, "Jeu");
    CHECK_EQ(config.profiles.size(), 2u);
}

TEST(removingAConfigFallsBack) {
    Config config;
    CHECK(!config.removeProfile(1));  // La dernière générale.
    setInterval(config, 10);
    config.addGeneral();
    setInterval(config, 20);
    config.addGeneral();
    setInterval(config, 30);
    config.enableApp({"com.jeu", "Jeu"});
    config.activate(config.profileFor("com.jeu"));
    CHECK(config.removeProfile(config.activeProfile));
    CHECK_EQ(config.timing.interval.ms, 30);
    CHECK(config.removeProfile(config.generalProfile));
    CHECK_EQ(config.timing.interval.ms, 20);
    CHECK(config.removeProfile(config.generalProfiles().front()));
    CHECK_EQ(config.timing.interval.ms, 20);
    CHECK_EQ(config.profiles.size(), 1u);
    CHECK(!config.removeProfile(77));
    while (config.addGeneral()) {}
    CHECK_EQ(config.generalProfiles().size(), kMaxGeneralConfigs);
}

TEST(brokenConfigsAreRepaired) {
    // Un fichier d'avant les configs : tout devient la première générale.
    const Config old = read("version=2\ninterval_ms=70\n[cursor]\nid=4\n");
    CHECK_EQ(old.profiles.size(), 1u);
    CHECK_EQ(old.activeProfile, old.generalProfile);
    CHECK_EQ(old.timing.interval.ms, 70);

    const Config config = read(
        "version=2\nactive_profile=9\ngeneral_profile=3\n[cursor]\nid=1\n"
        "[profile_cursor]\nid=8\n"
        "[profile]\nid=3\napp=com.jeu\nlabel=A = B\ninterval_ms=5\n[profile_cursor]\nid=0\n"
        "[profile_cursor]\nid=2\ntrigger=1\nafter_cursor=2\n"
        "[profile]\nid=3\napp=com.double\n[profile]\nid=5\napp=com.jeu\n[profile]\n");
    CHECK_EQ(config.cursors.size(), 1u);
    const Profile* game = config.appProfile("com.jeu");
    CHECK(game && game->id == 3 && game->app.label == "A = B");
    if (!game) return;
    CHECK_EQ(game->setup.timing.interval.ms, 5);
    CHECK_EQ(game->setup.cursors.size(), 2u);
    CHECK(game->setup.cursors[1].trigger == Trigger::Interval);
    CHECK(config.appProfile("com.double") == nullptr);
    CHECK(config.findProfile(config.generalProfile)->general());
    CHECK_EQ(config.activeProfile, config.generalProfile);
    CHECK(read(serialize(config)) == config);

    Config odd;
    odd.enableApp({"com.jeu", "Sur\ndeux [lignes]=1"});
    CHECK_EQ(read(serialize(odd)).profiles.back().app.label, "Sur deux [lignes]=1");
}

TEST(swipesStayOnTheScreen) {
    Cursor cursor;
    cursor.position = {0.5f, 0.9f};
    cursor.setMotion(Motion::Swipe);
    CHECK(cursor.customised());
    CHECK(cursor.swipeTo().y < cursor.position.y);  // Vers le haut, comme pour faire défiler.
    cursor.position.y = 0.05f;
    CHECK_EQ(cursor.swipeTo().y, 0.f);
    cursor.setMotion(Motion::Swipe);  // Plus de place au-dessus : vers le bas.
    CHECK(cursor.swipeTo().y > 0.25f);
    cursor.swipeBy = {3, -3};
    CHECK(cursor.swipeTo() == (Point{1, 0}));
}

TEST(swipeEndsMoveSeparately) {
    Cursor cursor;
    cursor.position = {0.5f, 0.5f};
    cursor.setMotion(Motion::Swipe);
    cursor.moveSwipeEnd({0.25f, 0.75f});
    CHECK(cursor.position == (Point{0.5f, 0.5f}));
    cursor.moveStart({1.5f, 0.125f});  // Ramené sur l'écran.
    CHECK(cursor.position == (Point{1, 0.125f}));
    CHECK(cursor.swipeTo() == (Point{0.25f, 0.75f}));
}

TEST(distanceToASegment) {
    CHECK_EQ(distanceToSegment({5, 3}, {0, 0}, {10, 0}), 3.f);
    CHECK_EQ(distanceToSegment({-4, 3}, {0, 0}, {10, 0}), 5.f);
    CHECK_EQ(distanceToSegment({13, 4}, {0, 0}, {10, 0}), 5.f);
    CHECK_EQ(distanceToSegment({3, 4}, {0, 0}, {0, 0}), 5.f);
}

TEST(valuesAreBroughtBackWithinBounds) {
    const Config low = read(
        "version=2\ninterval_ms=-7\npress_ms=-1\nclick_limit=-1\npanel_size=-1\ncursor_size=-1\n"
        "panel_opacity=0\npanel_y=-5\nnext_cursor_id=-3\n"
        "[cursor]\nid=-4\nx=-1\ny=-1\ncolor_tolerance=-1\nafter_delay_ms=-1\ncolor=-1\n");
    CHECK(low.timing.interval.ms == 0 && low.timing.press.ms == 0 && low.timing.clickLimit == 0);
    CHECK(low.panelSize == 0 && low.cursorSize == 0 && low.panelOpacity == kMinOpacity);
    CHECK(low.panelY == 0 && low.cursors[0].position.x == 0 && low.cursors[0].position.y == 0);
    CHECK(low.cursors[0].watch.tolerance == 0 && low.cursors[0].linkDelay.ms == 0);

    const std::string huge = "99999999999999999999999\n";
    const Config high = read(
        "version=2\ninterval_ms=" + huge + "press_ms=" + huge + "click_limit=" + huge +
        "panel_size=" + huge + "cursor_size=9\npanel_opacity=101\npanel_y=10001\n" +
        "next_cursor_id=" + huge + "[cursor]\nid=" + huge + "x=" + huge + "after_cursor=" + huge +
        "color_tolerance=101\nafter_delay_ms=" + huge + "color=" + huge + "tint=1000000\n");
    CHECK(high.timing.interval.ms == kMaxDurationMs && high.timing.press.ms == kMaxPressMs);
    CHECK(high.timing.clickLimit == kMaxClickLimit);
    CHECK(high.panelSize == 2 && high.cursorSize == 2 && high.panelOpacity == 100);
    CHECK(high.panelY == 1 && high.cursors[0].position.x == 1);
    CHECK(high.cursors[0].watch.tolerance == 100);
    CHECK_EQ(high.cursors[0].linkDelay.ms, kMaxDurationMs);
}

TEST(unknownChoicesKeepTheDefault) {
    Config defaults;
    defaults.language = Language::English;
    const Config r = deserialize(
        "version=2\nlanguage=9\ninterval_unit=4\n[cursor]\nid=1\ntrigger=5\ncolor_rule=-1\n",
        defaults);
    CHECK(r.language == Language::English && r.timing.interval.unit == Unit::Milliseconds);
    CHECK(r.cursors[0].trigger == Trigger::Interval && r.cursors[0].watch.rule == ScreenRule::Off);
}

TEST(damagedFilesStillLoad) {
    CHECK_EQ(serialize(read("")), serialize(Config{}));
    CHECK_EQ(serialize(read("=\nrien\n\n[\n[]\n==\n\xFF\xFE=\x01\n")), serialize(Config{}));
    CHECK_EQ(read("version=2\n").cursors.size(), 1u);
    CHECK_EQ(read("version=2\npanel_y=abc\npanel_size=2x\n").panelSize, Config{}.panelSize);

    // Un en-tête abîmé ne déborde ni sur le curseur d'avant, ni sur les clés globales.
    const Config r = read("[cursor]\nid=1\nx=1000\n[curs\nx=9000\ncompact=1\n[cursor]\nid=2\n");
    CHECK_EQ(r.cursors.size(), 2u);
    CHECK(near(r.cursors[0].position.x, 0.1f) && !r.compact);

    // Coupé n'importe où, le fichier donne toujours une configuration saine.
    const std::string text = serialize(richConfig());
    for (std::size_t size = 0; size < text.size(); ++size) read(text.substr(0, size));
}

TEST(tooManyCursorsAreIgnored) {
    std::string text = "version=2\n";
    for (int id = 1; id <= 40; ++id) text += "[cursor]\nid=" + std::to_string(id) + "\n";
    const Config r = read(text);
    CHECK_EQ(r.cursors.size(), kMaxCursors);
    CHECK_EQ(r.cursors.back().id, static_cast<int>(kMaxCursors));
}

TEST(identifiersBecomeUnique) {
    // 3 en double, un manquant, un nul ; le lien vers 3 garde le premier du nom.
    const Config r = read(
        "version=2\nnext_cursor_id=1\n[cursor]\nid=3\n[cursor]\nid=3\n[cursor]\nx=1\n"
        "[cursor]\nid=0\n[cursor]\nid=7\ntrigger=1\nafter_cursor=3\n");
    CHECK_EQ(r.cursors.size(), 5u);
    CHECK_EQ(r.cursors[0].id, 3);
    CHECK(r.cursors[1].id > 7 && r.cursors[2].id > 7 && r.cursors[3].id > 7);
    CHECK_EQ(r.cursors[4].linkedTo, 3);

    // Le curseur sans identifiant ne doit pas devenir par hasard celui d'un lien cassé.
    const Config broken = read(
        "version=2\n[cursor]\nid=1\ntrigger=1\nafter_cursor=2\n[cursor]\nx=1\n");
    CHECK(followsNobody(broken.cursors[0]));
}

TEST(brokenLinksAreRemoved) {
    const Config r = read(
        "version=2\n"
        "[cursor]\nid=4\ntrigger=1\nafter_cursor=1\n"   // Suit une boucle sans en être.
        "[cursor]\nid=1\ntrigger=1\nafter_cursor=2\n"   // 1 → 2 → 3 → 1.
        "[cursor]\nid=2\ntrigger=1\nafter_cursor=3\n"
        "[cursor]\nid=3\ntrigger=1\nafter_cursor=1\n"
        "[cursor]\nid=5\ntrigger=1\nafter_cursor=5\n"
        "[cursor]\nid=6\ntrigger=1\nafter_cursor=99\n"
        "[cursor]\nid=7\ntrigger=1\n");
    CHECK(followsNobody(*r.find(1)));  // Un seul lien de la boucle suffit à l'ouvrir.
    CHECK(r.find(2)->linkedTo == 3 && r.find(3)->linkedTo == 1);
    CHECK_EQ(r.find(4)->linkedTo, 1);
    CHECK(followsNobody(*r.find(5)) && followsNobody(*r.find(6)) && followsNobody(*r.find(7)));
}

// --- Textes --------------------------------------------------------------------------------

TEST(everyTextExistsInEveryLanguage) {
    constexpr Text kTexts[] = {
#define X(id, fr, en) Text::id,
        HELIX_TEXTS(X)
#undef X
    };
    const Strings french(Language::French);
    const Strings english(Language::English);
    for (const Text text : kTexts) {
        const std::string fr = french(text);
        const std::string en = english(text);
        CHECK(!fr.empty() && !en.empty());
        CHECK_EQ(fr.find("{}") == std::string::npos, en.find("{}") == std::string::npos);
    }
    CHECK_EQ(french(Text::CursorNumber, "3"), "Curseur 3");
    CHECK_EQ(english(Text::CursorNumber, "3"), "Cursor 3");
    CHECK_EQ(english(Text::Confirm, "3"), "Confirm");  // Rien à remplacer.
}

TEST(numbersFollowTheLanguage) {
    const Strings french(Language::French);
    const Strings english(Language::English);
    CHECK_EQ(french.number({1'500, Unit::Seconds}), "1,5");
    CHECK_EQ(english.number({1'500, Unit::Seconds}), "1.5");
    CHECK_EQ(french.duration({1'500, Unit::Seconds}), "1,5 s");
    CHECK_EQ(english.duration({5'400'000, Unit::Hours}), "1.5 h");
    CHECK_EQ(french.percent(60), "60 %");
    CHECK_EQ(english.percent(60), "60%");
}

TEST(clickRateReadsNaturally) {
    const Strings french(Language::French);
    CHECK_EQ(french.clickRate(0), "vitesse max");
    CHECK_EQ(french.clickRate(100), "10 clics/s");
    CHECK_EQ(french.clickRate(300), "3,3 clics/s");
    CHECK_EQ(french.clickRate(700), "1,4 clic/s");  // Singulier en dessous de 2.
    CHECK_EQ(french.clickRate(1'000), "1 clic/s");
    CHECK_EQ(french.clickRate(5'000), "12 clics/min");
    CHECK_EQ(french.clickRate(7'200'000), "12 clics/jour");
    CHECK(french.clickRate(999'999'999'999).empty());

    const Strings english(Language::English);
    CHECK_EQ(english.clickRate(0), "max speed");
    CHECK_EQ(english.clickRate(100), "10 clicks/s");
    CHECK_EQ(english.clickRate(700), "1.4 clicks/s");  // Pluriel sauf pour 1.
    CHECK_EQ(english.clickRate(1'000), "1 click/s");
    CHECK_EQ(english.clickRate(5'000), "12 clicks/min");
    CHECK_EQ(english.clickRate(7'200'000), "12 clicks/day");
    CHECK(english.clickRate(999'999'999'999).empty());
}

TEST(waitsReadWellInBothLanguages) {
    const Strings french(Language::French);
    const Strings english(Language::English);
    const Duration tenth{100, Unit::Milliseconds};
    CHECK_EQ(french.wait(tenth, {false, {300, Unit::Milliseconds}}), "100 ms");
    CHECK_EQ(french.wait(tenth, {true, {300, Unit::Milliseconds}}), "100–300 ms");
    CHECK_EQ(french.wait({500, Unit::Milliseconds}, {true, tenth}), "100–500 ms");
    CHECK_EQ(french.wait(tenth, {true, tenth}), "100 ms");
    CHECK_EQ(french.wait({800, Unit::Milliseconds}, {true, {1'500, Unit::Seconds}}),
             "800 ms – 1,5 s");
    CHECK_EQ(english.wait({1'500, Unit::Seconds}, {true, {3'000, Unit::Seconds}}), "1.5–3 s");
}

TEST(anUntouchedPanelMovesOffTheCards) {
    const auto height = [](const std::string& text) { return deserialize(text, {}).panelY; };
    CHECK(near(height("version=2\npanel_y=1400\n"), kPanelY));  // L'ancienne place d'office.
    CHECK(near(height("version=2\npanel_y=1401\n"), 0.1401f));  // Une place choisie.
    CHECK(near(height("version=2\ntool_clicker=1\npanel_y=1400\n"), 0.14f));
}

// --- Vidéo -----------------------------------------------------------------------------------------

TEST(scenariosFollowTheirCursors) {
    Config config = withCursors(3);
    config.find(2)->ownTiming = true;  // Des curseurs déjà réglés : ils continuent de cliquer.
    const int id = config.addScenario()->id;
    CHECK(!config.onlyScenarios && config.numberOfScenario(id) == 1 && config.numberOfScenario(99) == 0);
    follow(config, 3, 2);
    CHECK(config.addStep(id, {StepKind::Cursor, 2}) && config.addStep(id, {StepKind::Wait}) &&
          config.addStep(id, {StepKind::Cursor, 1}));
    CHECK(config.find(2)->trigger == Trigger::Scenario && config.scenarioOf(2) == id && config.scenarioOf(3) == 0);
    CHECK(!config.canLink(3, 2));  // Un curseur de scénario ne se suit pas.
    CHECK(!config.addStep(id, {StepKind::Cursor, 77}) && !config.addStep(99, {StepKind::Wait}));
    CHECK(config.removeCursor(2));
    CHECK_EQ(config.findScenario(id)->steps.size(), 2u);  // Son action part avec lui.
    CHECK_EQ(config.scenarioOf(1), id);
    config.removeScenario(id);
    CHECK(config.scenarios.empty() && config.find(1)->trigger == Trigger::Scenario);
    for (std::size_t i = 0; i < kMaxScenarios; ++i) CHECK(config.addScenario() != nullptr);
    CHECK(config.addScenario() == nullptr);

    // Le curseur de départ, jamais réglé, n'a pas à cliquer au milieu du premier scénario.
    Config fresh;
    fresh.addScenario();
    CHECK(fresh.onlyScenarios);
}

TEST(conditionsAreFoundWhereTheyAre) {
    Config config = withCursors(2);
    Scenario& scenario = *config.addScenario();
    scenario.conditions.resize(2);
    CHECK(config.find(ConditionRef::ofCursor(2)) == &config.find(2)->watch);
    CHECK(config.find(ConditionRef{0, scenario.id, 1}) == &scenario.conditions[1]);
    for (const ConditionRef gone : {ConditionRef{}, ConditionRef::ofCursor(9), ConditionRef{0, scenario.id, 2},
                                    ConditionRef{0, 9, 0}, ConditionRef{0, scenario.id, ConditionRef::kNew},
                                    ConditionRef{ConditionRef::kNew, scenario.id, 0}}) {
        CHECK(config.find(gone) == nullptr);
    }
}

TEST(damagedScenariosAreRepaired) {
    const Config config = deserialize(
        "version=2\n[cursor]\nid=1\n[scenario_step]\nkind=2\n[scenario]\nid=4\n[scenario_condition]\n"
        "color_rule=0\n[scenario_step]\nkind=1\ncursor=1\n[scenario_step]\nkind=1\ncursor=55\n"
        "[scenario_step]\nkind=99\ntimes=0\n[scenario]\nid=4\n", Config{});
    CHECK_EQ(config.scenarios.size(), 2u);
    CHECK(config.scenarios[0].id == 4 && config.scenarios[1].id != 4 && config.nextScenarioId > 5);
    CHECK(config.scenarios[0].conditions.size() == 1 && config.scenarios[0].conditions[0].active());
    CHECK_EQ(config.scenarios[0].steps.size(), 2u);  // Le curseur 55 n'existe pas.
    CHECK_EQ(config.scenarios[0].steps[1].times, 1);
    // Chaque config garde les siens.
    Config two = config;
    two.enableApp({"com.jeu", "Jeu"});
    two.scenarios.clear();
    const Config read = deserialize(serialize(two), Config{});
    CHECK(read == two && read.scenarios.empty() && read.profiles.back().setup.scenarios.size() == 2);
}

TEST(picturesInUseAreKnown) {
    Config config;
    CHECK(config.images().empty());
    config.cursors.front().watch.image = 3;
    config.enableApp({"com.jeu", "Jeu"});  // Une copie, qui partage la même image.
    CHECK(config.images() == std::set<int>{3});
    config.cursors.front().watch.image = 5;
    CHECK(config.images() == (std::set<int>{3, 5}));
    config.addScenario()->conditions.emplace_back().image = 8;
    CHECK(config.images() == (std::set<int>{3, 5, 8}));
}

TEST(theBestQualityComesFirst) {
    CHECK_EQ(Config{}.captureQuality, kLossless);
    CHECK_EQ(Config{}.recording.quality, kBestVideo);
    const auto video = [](const std::string& text) {
        return deserialize("version=2\n" + text, {}).recording.quality;
    };
    CHECK_EQ(video("record_quality=1\n"), kBestVideo);  // L'ancienne valeur d'office.
    CHECK_EQ(video("record_quality=0\n"), 0);           // Une valeur choisie.
    CHECK_EQ(video("record_quality=1\ncapture_quality=100\n"), 1);
    CHECK_EQ(deserialize("version=2\ncapture_quality=3\n", {}).captureQuality, kMinCaptureQuality);
}

TEST(pausesLeaveNoHole) {
    Pauses pauses;
    CHECK(!pauses.now() && *pauses.place(500) == 500);
    pauses.end(100);  // Rien à finir.
    pauses.begin(1000);
    pauses.begin(1200);  // Déjà en pause.
    CHECK(pauses.now());
    CHECK_EQ(*pauses.place(999), 999);
    CHECK(!pauses.place(1000) && !pauses.place(5000));
    CHECK_EQ(pauses.before(1500), 500);  // Le chronomètre n'avance plus.
    CHECK_EQ(1500 - pauses.before(1500), 3000 - pauses.before(3000));
    pauses.end(4000);
    CHECK(!pauses.now());
    CHECK_EQ(*pauses.place(999), 999);  // Une image en retard garde sa place.
    CHECK(!pauses.place(3999));
    CHECK_EQ(*pauses.place(4000), 1000);  // La suite s'enchaîne.
    pauses.begin(6000);
    pauses.end(6500);
    CHECK_EQ(*pauses.place(7000), 3500);
    // Les images que l'encodeur finissait quand la pause a commencé : gardées, mais invisibles.
    Pauses late;
    late.begin(2'000'000);
    CHECK_EQ(*late.squeeze(2'000'000), 2'000'000);
    CHECK_EQ(*late.squeeze(2'100'000), 2'005'000);
    CHECK(!late.squeeze(1'999'999) && !late.squeeze(2'600'000));
    late.end(5'000'000);
    CHECK(!late.squeeze(5'000'000));
    CHECK_EQ(*late.place(5'100'000), 2'100'000);
    late.begin(6'000'000);
    CHECK_EQ(*late.squeeze(6'040'000), 3'002'000);

    CHECK_EQ(clockTime(7), "0:07");
    CHECK_EQ(clockTime(754), "12:34");
    CHECK_EQ(clockTime(3723), "1:02:03");
}

TEST(videoFormatsGoFromBestToModest) {
    const Size phone{1080, 2460};
    const auto best = [&](int quality, bool smooth) {
        return videoFormats(phone, {quality, smooth, Sound::None}).front();
    };
    CHECK(best(2, true).width == 1080 && best(2, true).height == 2460 && best(2, true).fps == 60);
    CHECK(best(1, false).width == 1080 && best(1, false).fps == 30);
    CHECK(best(0, true).width == 720 && best(0, true).height == 1640);
    CHECK(best(0, true).bitrate < best(1, true).bitrate);
    CHECK(best(1, true).bitrate < best(2, true).bitrate);

    for (const Size screen : {phone, Size{2460, 1080}, Size{1440, 3120}, Size{2560, 1600},
                              Size{601, 963}, Size{320, 480}}) {
        for (int quality = 0; quality < 3; ++quality) {
            for (const bool smooth : {false, true}) {
                const auto formats = videoFormats(screen, {quality, smooth, Sound::None});
                CHECK(!formats.empty());
                for (const VideoFormat& f : formats) {
                    CHECK(f.width >= 2 && f.height >= 2 && f.width % 2 == 0 && f.height % 2 == 0);
                    CHECK(f.fps == 30 || (smooth && f.fps == 60));
                    CHECK(f.bitrate >= 2'000'000 && f.bitrate <= 50'000'000);
                }
                for (std::size_t i = 1; i < formats.size(); ++i) {
                    CHECK(formats[i].width <= formats[0].width);
                    CHECK(!(formats[i] == formats[i - 1]));
                }
            }
        }
    }
    CHECK(videoFormats({0, 0}, {}).empty());
}

HELIX_TEST_MAIN()
