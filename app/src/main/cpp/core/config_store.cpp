#include "core/config_store.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <vector>

namespace helix {
namespace {

constexpr int kVersion = 2;
constexpr const char* kCursorHeader = "[cursor]";
// Un scénario, suivi de ses conditions et de ses actions.
constexpr const char* kScenarioHeader = "[scenario]";
constexpr const char* kConditionHeader = "[scenario_condition]";
constexpr const char* kStepHeader = "[scenario_step]";
// Les autres configs, chacune suivie de ses curseurs et de ses scénarios. La config active est écrite avec le reste, au
// début : un Helix d'avant les configs la relit, et ignore celles-ci.
constexpr const char* kProfileHeader = "[profile]";
constexpr const char* kProfileCursorHeader = "[profile_cursor]";
constexpr const char* kProfileScenarioHeader = "[profile_scenario]";
// Les fractions sont écrites en entiers pour ne pas dépendre du séparateur décimal local.
constexpr int kFractionScale = 10'000;
// Très au-delà du besoin, et assez loin de la limite d'un int pour numéroter sans déborder.
constexpr int kMaxCursorId = 1'000'000'000;
constexpr int kMaxProfileId = 1'000'000'000;
constexpr int kMaxScenarioId = 100'000'000;  // Voir conditionId(), qui le multiplie.

// --- Les réglages sauvegardés --------------------------------------------------------------
// Une ligne par réglage, qui sert dans les deux sens : `file` est un Writer ou un Reader.
// Ne pas renommer une clé : les fichiers déjà enregistrés sur les téléphones l'utilisent.

void visitSpread(auto& file, const std::string& key, auto& spread) {
    file.flag(key + "_random", spread.on);
    file.duration(key + "_up_to", spread.upTo, kMaxDurationMs);
}

void visitTiming(auto& file, auto& timing) {
    file.duration("interval", timing.interval, kMaxDurationMs);
    visitSpread(file, "interval", timing.intervalSpread);
    file.duration("press", timing.press, kMaxPressMs);
    file.number("click_limit", timing.clickLimit, 0, kMaxClickLimit);
}

// Tout d'une config, sauf ses curseurs.
void visitSetup(auto& file, auto& setup) {
    visitTiming(file, setup.timing);
    file.number("next_cursor_id", setup.nextCursorId, 1, kMaxCursorId);
    file.number("next_scenario_id", setup.nextScenarioId, 1, kMaxScenarioId);
    file.flag("only_scenarios", setup.onlyScenarios);
    file.flag("pause_on_touch", setup.pauseOnTouch);
    file.duration("resume_after", setup.resumeAfter, kMaxDurationMs);
}

void visitProfile(auto& file, auto& profile) {
    file.number("id", profile.id, 0, kMaxProfileId);
    file.text("app", profile.app.package);
    file.text("label", profile.app.label);
    file.flag("on", profile.on);
}

void visitGlobals(auto& file, auto& config) {
    file.choice("language", config.language, kLastLanguage);
    visitSetup(file, config);
    file.number("next_profile_id", config.nextProfileId, 1, kMaxProfileId);
    file.number("next_image", config.nextImage, 1, kMaxCursorId);
    file.number("active_profile", config.activeProfile, 0, kMaxProfileId);
    file.number("general_profile", config.generalProfile, 0, kMaxProfileId);
    file.flag("check_updates", config.checkUpdates);
    file.version("dismissed_update", config.dismissedUpdate);
    file.flag("tool_clicker", config.tools.clicker);
    file.flag("tool_capture", config.tools.capture);
    file.flag("tool_recorder", config.tools.recorder);
    file.number("capture_quality", config.captureQuality, kMinCaptureQuality, kLossless);
    file.number("record_quality", config.recording.quality, 0, kBestVideo);
    file.flag("record_smooth", config.recording.smooth);
    file.choice("record_sound", config.recording.sound, kLastSound);
    file.number("panel_size", config.panelSize, 0, 2);
    file.number("cursor_size", config.cursorSize, 0, 2);
    file.number("panel_opacity", config.panelOpacity, kMinOpacity, 100);
    file.flag("panel_right", config.panelOnRight);
    file.fraction("panel_y", config.panelY);
    file.flag("keep_awake", config.keepAwake);
    file.flag("overlay_visible", config.overlayVisible);
    file.flag("compact", config.compact);
}

void visitCondition(auto& file, auto& condition) {
    file.choice("color_rule", condition.rule, kLastScreenRule);
    file.color("color", condition.rgb);
    file.number("color_tolerance", condition.tolerance, 0, 100);
    file.flag("color_recheck", condition.recheck);
    file.flag("color_chosen", condition.chosen);
    file.flag("color_again", condition.again);
    file.duration("color_settle", condition.settle, kMaxDurationMs);
    file.choice("watch_target", condition.target, kLastTarget);
    file.number("image", condition.image, 0, kMaxCursorId);
    file.number("image_likeness", condition.likeness, kMinLikeness, 100);
    file.fraction("image_click_x", condition.clickAt.x);
    file.fraction("image_click_y", condition.clickAt.y);
    file.text("text", condition.text);
    file.flag("text_number", condition.readsNumber);
    file.number("text_limit", condition.limit, 0, kMaxNumber);
    file.fraction("text_x", condition.zone.x);
    file.fraction("text_y", condition.zone.y);
    file.fraction("text_w", condition.zone.w);
    file.fraction("text_h", condition.zone.h);
    file.fraction("spot_x", condition.spot.x);
    file.fraction("spot_y", condition.spot.y);
}

void visitCursor(auto& file, auto& cursor) {
    file.number("id", cursor.id, 0, kMaxCursorId);
    file.fraction("x", cursor.position.x);
    file.fraction("y", cursor.position.y);
    file.flag("enabled", cursor.enabled);
    file.flag("own_timing", cursor.ownTiming);
    visitTiming(file, cursor.timing);
    file.choice("trigger", cursor.trigger, kLastTrigger);
    file.number("after_cursor", cursor.linkedTo, 0, kMaxCursorId);
    file.duration("after_delay", cursor.linkDelay, kMaxDurationMs);
    visitSpread(file, "after_delay", cursor.linkSpread);
    visitCondition(file, cursor.watch);
    file.choice("method", cursor.method, kLastClickMethod);
    file.choice("motion", cursor.motion, kLastMotion);
    file.offset("swipe_x", cursor.swipeBy.x);
    file.offset("swipe_y", cursor.swipeBy.y);
    file.duration("swipe", cursor.swipeTime, kMaxPressMs);
    file.duration("hold_start", cursor.holdStart, kMaxPressMs);
    file.duration("hold_end", cursor.holdEnd, kMaxPressMs);
    file.color("tint", cursor.tint);
}

void visitScenario(auto& file, auto& scenario) {
    file.number("id", scenario.id, 0, kMaxScenarioId);
    file.flag("enabled", scenario.enabled);
    file.choice("match", scenario.match, kLastMatch);
    file.flag("each_time", scenario.eachTime);
    file.duration("rest", scenario.rest, kMaxDurationMs);
    file.number("limit", scenario.limit, 0, kMaxClickLimit);
}

void visitStep(auto& file, auto& step) {
    file.choice("kind", step.kind, kLastStepKind);
    file.number("cursor", step.cursor, 0, kMaxCursorId);
    file.number("times", step.times, 1, kMaxClickLimit);
    file.duration("wait", step.wait, kMaxDurationMs);
}

// --- Écriture ------------------------------------------------------------------------------

class Writer {
public:
    void header(const char* name) { text_ += std::string(name) + '\n'; }
    void number(const std::string& key, std::int64_t value, std::int64_t, std::int64_t) {
        line(key, std::to_string(value));
    }
    void flag(const std::string& key, bool value) { line(key, value ? "1" : "0"); }
    void fraction(const std::string& key, float value) {
        line(key, std::to_string(std::lround(value * kFractionScale)));
    }
    void offset(const std::string& key, float value) { fraction(key, value); }
    void color(const std::string& key, std::uint32_t rgb) {
        char hex[7];
        std::snprintf(hex, sizeof hex, "%06X", static_cast<unsigned>(rgb & 0xFFFFFF));
        line(key, hex);
    }
    template <class Enum>
    void choice(const std::string& key, Enum value, Enum) {
        line(key, std::to_string(static_cast<int>(value)));
    }
    void duration(const std::string& key, Duration value, std::int64_t) {
        line(key + "_ms", std::to_string(value.ms));
        choice(key + "_unit", value.unit, kLastUnit);
    }

    void version(const std::string& key, const Version& value) { line(key, toString(value)); }
    void text(const std::string& key, std::string value) {
        // Une valeur tient sur une ligne : un nom d'appli peut contenir n'importe quoi.
        std::replace_if(value.begin(), value.end(),
                        [](char c) { return static_cast<unsigned char>(c) < ' '; }, ' ');
        line(key, value);
    }

    std::string written() const { return text_; }

private:
    void line(const std::string& key, const std::string& value) {
        text_ += key + '=' + value + '\n';
    }
    std::string text_;
};

// --- Lecture -------------------------------------------------------------------------------

using Section = std::map<std::string, std::string>;  // Clé, valeur telle qu'écrite.

// Une clé absente ou illisible laisse la valeur en place ; un nombre trop grand est borné.
class Reader {
public:
    explicit Reader(const Section& section) : section_(section) {}

    template <class Number>
    void number(const std::string& key, Number& value, std::int64_t lo, std::int64_t hi) const {
        std::int64_t read = 0;
        if (parse(key, 10, read)) value = static_cast<Number>(std::clamp(read, lo, hi));
    }
    void flag(const std::string& key, bool& value) const {
        std::int64_t read = 0;
        if (parse(key, 10, read)) value = read != 0;
    }
    void fraction(const std::string& key, float& value) const { scaled(key, value, 0); }
    // Comme une fraction, mais dans les deux sens.
    void offset(const std::string& key, float& value) const { scaled(key, value, -kFractionScale); }
    void color(const std::string& key, std::uint32_t& rgb) const {
        std::int64_t read = 0;
        if (parse(key, 16, read)) {
            rgb = static_cast<std::uint32_t>(std::clamp<std::int64_t>(read, 0, 0xFFFFFF));
        }
    }
    // Un choix inconnu est ignoré : le borner donnerait un autre choix, pris au hasard.
    template <class Enum>
    void choice(const std::string& key, Enum& value, Enum last) const {
        std::int64_t read = 0;
        if (parse(key, 10, read) && read >= 0 && read <= static_cast<int>(last)) {
            value = static_cast<Enum>(read);
        }
    }
    void version(const std::string& key, Version& value) const {
        const auto found = section_.find(key);
        if (found != section_.end()) value = parseVersion(found->second).value_or(value);
    }
    void text(const std::string& key, std::string& value) const {
        const auto found = section_.find(key);
        if (found != section_.end()) value = found->second;
    }
    bool is(const std::string& key, const std::string& written) const {
        const auto found = section_.find(key);
        return found != section_.end() && found->second == written;
    }
    void duration(const std::string& key, Duration& value, std::int64_t maxMs) const {
        number(key + "_ms", value.ms, 0, maxMs);
        choice(key + "_unit", value.unit, kLastUnit);
    }

private:
    void scaled(const std::string& key, float& value, std::int64_t lo) const {
        std::int64_t read = 0;
        if (!parse(key, 10, read)) return;
        value = static_cast<float>(std::clamp<std::int64_t>(read, lo, kFractionScale)) /
                static_cast<float>(kFractionScale);
    }
    bool parse(const std::string& key, int base, std::int64_t& value) const {
        const auto it = section_.find(key);
        if (it == section_.end()) return false;
        const char* text = it->second.c_str();
        char* end = nullptr;
        value = std::strtoll(text, &end, base);  // Sature au lieu de déborder.
        return end != text && *end == '\0';
    }
    const Section& section_;
};

struct File {
    struct SavedScenario {
        Section scenario;
        std::vector<Section> conditions;
        std::vector<Section> steps;
    };
    struct Saved {
        Section profile;
        std::vector<Section> cursors;
        std::vector<SavedScenario> scenarios;
    };
    Section globals;
    std::vector<Section> cursors;
    std::vector<SavedScenario> scenarios;
    std::vector<Saved> profiles;
};

File split(const std::string& text) {
    File file;
    Section unknown;  // Ce qui suit un en-tête inconnu ou abîmé ne doit pas déborder ailleurs.
    Section* current = &file.globals;
    std::vector<File::SavedScenario>* scenarios = nullptr;  // Ceux où ranger conditions et actions.
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (line == kCursorHeader) {
            current = &file.cursors.emplace_back();
        } else if (line == kScenarioHeader || (line == kProfileScenarioHeader && !file.profiles.empty())) {
            scenarios = line == kScenarioHeader ? &file.scenarios : &file.profiles.back().scenarios;
            current = &scenarios->emplace_back().scenario;
        } else if (line == kConditionHeader && scenarios) {
            current = &scenarios->back().conditions.emplace_back();
        } else if (line == kStepHeader && scenarios) {
            current = &scenarios->back().steps.emplace_back();
        } else if (line == kProfileHeader) {
            scenarios = nullptr;  // La liste des configs va s'allonger : ne plus la désigner.
            current = &file.profiles.emplace_back().profile;
        } else if (line == kProfileCursorHeader && !file.profiles.empty()) {
            current = &file.profiles.back().cursors.emplace_back();
        } else if (line.starts_with('[')) {
            current = &unknown;
        } else if (const auto eq = line.find('='); eq != std::string::npos) {
            (*current)[line.substr(0, eq)] = line.substr(eq + 1);
        }
    }
    return file;
}

// Version 1 : un seul viseur, décrit parmi les clés globales. Les autres clés n'ont pas changé.
void readVersion1(const Section& globals, Config& config) {
    const Reader reader(globals);
    reader.number("target_size", config.cursorSize, 0, 2);
    reader.fraction("target_x", config.cursors.front().position.x);
    reader.fraction("target_y", config.cursors.front().position.y);
}

// Identifiants uniques et liens valides : le reste de l'appli s'y fie sans revérifier.
void repairLinks(Setup& setup) {
    for (const Cursor& cursor : setup.cursors) {
        // Au-dessus des liens aussi : un nouvel identifiant ne doit pas ranimer un lien cassé.
        setup.nextCursorId =
            std::max({setup.nextCursorId, cursor.id + 1, cursor.linkedTo + 1});
    }
    std::set<int> used;
    for (Cursor& cursor : setup.cursors) {
        if (cursor.id == 0 || !used.insert(cursor.id).second) cursor.id = setup.nextCursorId++;
    }
    for (Cursor& cursor : setup.cursors) {
        if (setup.canLink(cursor.id, cursor.linkedTo)) continue;
        if (cursor.linked()) cursor.trigger = Trigger::Interval;
        cursor.linkedTo = 0;
    }
    for (const Scenario& scenario : setup.scenarios) {
        setup.nextScenarioId = std::max(setup.nextScenarioId, scenario.id + 1);
    }
    std::set<int> scenarioIds;
    for (Scenario& scenario : setup.scenarios) {
        if (scenario.id == 0 || !scenarioIds.insert(scenario.id).second) {
            scenario.id = setup.nextScenarioId++;
        }
        std::erase_if(scenario.steps, [&setup](const Step& step) {
            return step.kind == StepKind::Cursor && !setup.find(step.cursor);
        });
    }
}

void readScenarios(std::vector<File::SavedScenario>& saved, Setup& setup) {
    saved.resize(std::min(saved.size(), kMaxScenarios));
    setup.scenarios.clear();
    for (File::SavedScenario& each : saved) {
        Scenario& scenario = setup.scenarios.emplace_back();
        Reader reader(each.scenario);
        visitScenario(reader, scenario);
        each.conditions.resize(std::min(each.conditions.size(), kMaxConditions));
        for (const Section& section : each.conditions) {
            ScreenCondition& condition = scenario.conditions.emplace_back();
            Reader own(section);
            visitCondition(own, condition);
            // Une condition éteinte ne veut rien dire ici.
            if (!condition.active()) condition.rule = ScreenRule::Is;
        }
        each.steps.resize(std::min(each.steps.size(), kMaxSteps));
        for (const Section& section : each.steps) {
            Reader own(section);
            visitStep(own, scenario.steps.emplace_back());
        }
    }
}

// Sans effet si le fichier n'en contient aucun : `setup` garde alors les siens.
void readCursors(std::vector<Section>& sections, Setup& setup) {
    if (sections.empty()) return;
    sections.resize(std::min(sections.size(), kMaxCursors));
    setup.cursors.clear();
    for (const Section& section : sections) {
        Reader reader(section);
        Cursor& cursor = setup.cursors.emplace_back();
        visitCursor(reader, cursor);
        // Fichier d'avant « color_chosen » : une couleur autre que le noir de départ a
        // forcément été choisie, et ne doit pas être remplacée.
        if (!section.contains("color_chosen")) cursor.watch.chosen = cursor.watch.rgb != 0;
    }
}

// Au moins une générale, une seule config par appli, des identifiants uniques et valides.
void repairProfiles(Config& config) {
    for (const Profile& profile : config.profiles) {
        config.nextProfileId = std::max(config.nextProfileId, profile.id + 1);
    }
    std::set<int> ids;
    std::set<std::string> apps;
    std::size_t generals = 0;
    std::erase_if(config.profiles, [&](const Profile& profile) {
        if (!ids.insert(profile.id).second || profile.id == 0) return true;
        if (profile.general()) return ++generals > kMaxGeneralConfigs;
        return !apps.insert(profile.app.package).second || apps.size() > kMaxAppConfigs;
    });
    if (config.generalProfiles().empty()) {
        config.profiles.insert(config.profiles.begin(), Profile{config.nextProfileId++, {}, true, {}});
    }
    const Profile* general = config.findProfile(config.generalProfile);
    if (!general || !general->general()) config.generalProfile = config.generalProfiles().front();
    if (!config.findProfile(config.activeProfile)) config.activeProfile = config.generalProfile;
    // Son contenu est déjà dans `config`.
    config.findProfile(config.activeProfile)->setup = Setup{};
}

}  // namespace

namespace {

void writeScenarios(Writer& writer, const Setup& setup, const char* header) {
    for (const Scenario& scenario : setup.scenarios) {
        writer.header(header);
        visitScenario(writer, scenario);
        for (const ScreenCondition& condition : scenario.conditions) {
            writer.header(kConditionHeader);
            visitCondition(writer, condition);
        }
        for (const Step& step : scenario.steps) {
            writer.header(kStepHeader);
            visitStep(writer, step);
        }
    }
}

}  // namespace

std::string serialize(const Config& config) {
    Writer writer;
    writer.number("version", kVersion, kVersion, kVersion);
    visitGlobals(writer, config);
    for (const Cursor& cursor : config.cursors) {
        writer.header(kCursorHeader);
        visitCursor(writer, cursor);
    }
    writeScenarios(writer, config, kScenarioHeader);
    for (const Profile& profile : config.profiles) {
        writer.header(kProfileHeader);
        visitProfile(writer, profile);
        if (profile.id == config.activeProfile) continue;
        visitSetup(writer, profile.setup);
        for (const Cursor& cursor : profile.setup.cursors) {
            writer.header(kProfileCursorHeader);
            visitCursor(writer, cursor);
        }
        writeScenarios(writer, profile.setup, kProfileScenarioHeader);
    }
    return writer.written();
}

Config deserialize(const std::string& text, const Config& defaults) {
    File file = split(text);
    Config config = defaults;
    Reader globals(file.globals);
    visitGlobals(globals, config);

    readCursors(file.cursors, config);
    if (file.cursors.empty() && !file.globals.contains("version")) {
        readVersion1(file.globals, config);
    }
    if (!file.scenarios.empty() || file.globals.contains("version")) readScenarios(file.scenarios, config);
    repairLinks(config);

    // Fichier d'avant les outils : une hauteur jamais choisie suit la nouvelle, le panneau
    // recouvrirait sinon une carte de l'écran principal.
    if (!file.globals.contains("tool_clicker") && globals.is("panel_y", "1400")) {
        config.panelY = kPanelY;
    }

    // Fichier d'avant le réglage des images : la qualité d'alors, jamais choisie, passe au mieux.
    if (!file.globals.contains("capture_quality") && globals.is("record_quality", "1")) {
        config.recording.quality = kBestVideo;
    }

    if (!file.profiles.empty()) config.profiles.clear();
    for (File::Saved& saved : file.profiles) {
        Reader reader(saved.profile);
        Profile& profile = config.profiles.emplace_back();
        visitProfile(reader, profile);
        visitSetup(reader, profile.setup);
        readCursors(saved.cursors, profile.setup);
        readScenarios(saved.scenarios, profile.setup);
        repairLinks(profile.setup);
    }
    repairProfiles(config);
    return config;
}

Config loadConfig(const std::string& path, const Config& defaults) {
    std::ifstream in(path);
    if (!in) return defaults;
    return deserialize({std::istreambuf_iterator<char>(in), {}}, defaults);
}

bool saveConfig(const Config& config, const std::string& path) {
    // Écriture à côté puis renommage : une coupure ne laisse jamais un fichier à moitié écrit.
    const std::string temp = path + ".tmp";
    {
        std::ofstream out(temp, std::ios::trunc);
        out << serialize(config);
        out.flush();
        if (!out) return false;
    }
#ifdef _WIN32
    std::remove(path.c_str());  // rename() n'écrase pas sous Windows (tests sur PC).
#endif
    return std::rename(temp.c_str(), path.c_str()) == 0;
}

}  // namespace helix
