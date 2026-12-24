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
// Les fractions sont écrites en entiers pour ne pas dépendre du séparateur décimal local.
constexpr int kFractionScale = 10'000;
// Très au-delà du besoin, et assez loin de la limite d'un int pour numéroter sans déborder.
constexpr int kMaxCursorId = 1'000'000'000;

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

void visitGlobals(auto& file, auto& config) {
    file.choice("language", config.language, kLastLanguage);
    visitTiming(file, config.timing);
    file.number("next_cursor_id", config.nextCursorId, 1, kMaxCursorId);
    file.flag("pause_on_touch", config.pauseOnTouch);
    file.duration("resume_after", config.resumeAfter, kMaxDurationMs);
    file.flag("check_updates", config.checkUpdates);
    file.version("dismissed_update", config.dismissedUpdate);
    file.number("panel_size", config.panelSize, 0, 2);
    file.number("cursor_size", config.cursorSize, 0, 2);
    file.number("panel_opacity", config.panelOpacity, kMinOpacity, 100);
    file.flag("panel_right", config.panelOnRight);
    file.fraction("panel_y", config.panelY);
    file.flag("overlay_visible", config.overlayVisible);
    file.flag("compact", config.compact);
}

void visitCursor(auto& file, auto& cursor) {
    file.number("id", cursor.id, 0, kMaxCursorId);
    file.fraction("x", cursor.position.x);
    file.fraction("y", cursor.position.y);
    file.flag("enabled", cursor.enabled);
    file.flag("own_timing", cursor.ownTiming);
    visitTiming(file, cursor.timing);
    file.choice("trigger", cursor.trigger, kLastTrigger);
    file.number("after_cursor", cursor.afterCursor, 0, kMaxCursorId);
    file.duration("after_delay", cursor.afterDelay, kMaxDurationMs);
    visitSpread(file, "after_delay", cursor.delaySpread);
    file.choice("color_rule", cursor.color.rule, kLastColorRule);
    file.color("color", cursor.color.rgb);
    file.number("color_tolerance", cursor.color.tolerance, 0, 100);
    file.flag("color_recheck", cursor.color.recheck);
    file.flag("color_chosen", cursor.color.chosen);
    file.choice("method", cursor.method, kLastClickMethod);
    file.choice("motion", cursor.motion, kLastMotion);
    file.offset("swipe_x", cursor.swipeBy.x);
    file.offset("swipe_y", cursor.swipeBy.y);
    file.duration("swipe", cursor.swipeTime, kMaxPressMs);
    file.duration("hold_start", cursor.holdStart, kMaxPressMs);
    file.duration("hold_end", cursor.holdEnd, kMaxPressMs);
    file.color("tint", cursor.tint);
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

    std::string text() const { return text_; }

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
    Section globals;
    std::vector<Section> cursors;
};

File split(const std::string& text) {
    File file;
    Section unknown;  // Ce qui suit un en-tête inconnu ou abîmé ne doit pas déborder ailleurs.
    Section* current = &file.globals;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (line == kCursorHeader) {
            current = &file.cursors.emplace_back();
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
void repairLinks(Config& config) {
    for (const Cursor& cursor : config.cursors) {
        // Au-dessus des liens aussi : un nouvel identifiant ne doit pas ranimer un lien cassé.
        config.nextCursorId =
            std::max({config.nextCursorId, cursor.id + 1, cursor.afterCursor + 1});
    }
    std::set<int> used;
    for (Cursor& cursor : config.cursors) {
        if (cursor.id == 0 || !used.insert(cursor.id).second) cursor.id = config.nextCursorId++;
    }
    for (Cursor& cursor : config.cursors) {
        if (config.canFollow(cursor.id, cursor.afterCursor)) continue;
        cursor.trigger = Trigger::Interval;
        cursor.afterCursor = 0;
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
    return writer.text();
}

Config deserialize(const std::string& text, const Config& defaults) {
    File file = split(text);
    Config config = defaults;
    Reader globals(file.globals);
    visitGlobals(globals, config);

    if (!file.cursors.empty()) {
        file.cursors.resize(std::min(file.cursors.size(), kMaxCursors));
        config.cursors.clear();
        for (const Section& section : file.cursors) {
            Reader reader(section);
            Cursor& cursor = config.cursors.emplace_back();
            visitCursor(reader, cursor);
            // Fichier d'avant « color_chosen » : une couleur autre que le noir de départ a
            // forcément été choisie, et ne doit pas être remplacée.
            if (!section.contains("color_chosen")) cursor.color.chosen = cursor.color.rgb != 0;
        }
    } else if (!file.globals.contains("version")) {
        readVersion1(file.globals, config);
    }
    repairLinks(config);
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
