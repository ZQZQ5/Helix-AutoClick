#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/config.h"
#include "core/picture.h"
#include "ui/cursor_mark.h"

// Une ligne de réglage, décrite par des données : l'hôte sait la placer, la dessiner et la
// toucher. Une page ne fait qu'assembler les fabriques ci-dessous.
namespace helix::menu {

// Marge de la carte, en dp : commune aux lignes, à l'en-tête et au clavier.
inline constexpr float kPadding = 16;

// Range la nouvelle valeur dans une copie de la configuration, que l'hôte applique ensuite.
using Store = std::function<void(Config&, int)>;
using Action = std::function<void()>;

struct Range {
    int min = 0;
    int max = 100;
    int step = 1;
};

struct Row {
    enum class Kind {
        Section, Note, Link, Switch, SwitchLink, Choice, Slider, Palette, Preview, Picture, Button
    };

    Kind kind = Kind::Note;
    std::string label;
    std::string value;                    // Texte à droite.
    std::optional<CursorMark> mark;       // Dessinée avant le libellé, ou dans l'aperçu.
    std::optional<std::uint32_t> swatch;  // Pastille de couleur, 0xRRGGBB.

    int current = 0;  // Interrupteur : 0 ou 1. Choix et palette : indice, -1 si aucun.
    std::vector<std::string> options;
    std::vector<std::uint32_t> colors;
    bool zeroIsOriginal = false;  // Dans la palette, 0 est le style d'origine et non le noir.
    Range range;
    std::function<Color(float)> track;  // Dégradé du curseur glissant, de 0 à 1.

    const helix::Picture* picture = nullptr;
    Point clickAt{};  // Sur l'image, en fraction de sa taille.
    bool showsClick = false;

    bool enabled = true;
    bool refreshes = false;  // Un lien qui agit sur place : une flèche ronde, pas un chevron.
    std::string confirm;  // Non vide : l'action demande un second appui, sous ce libellé.

    std::vector<Action> taps;  // Non vide : un choix dont chaque case agit, au lieu de régler.
    Store store;    // Interrupteur, choix, curseur glissant, palette (indice).
    Action action;  // Lien, bouton.

    bool switches() const { return kind == Kind::Switch || kind == Kind::SwitchLink; }
};

inline Row section(std::string label) {
    Row row;
    row.kind = Row::Kind::Section;
    row.label = std::move(label);
    return row;
}

inline Row note(std::string text) {
    Row row;
    row.kind = Row::Kind::Note;
    row.label = std::move(text);
    return row;
}

inline Row link(std::string label, std::string value, Action action) {
    Row row;
    row.kind = Row::Kind::Link;
    row.label = std::move(label);
    row.value = std::move(value);
    row.action = std::move(action);
    return row;
}

inline Row toggle(std::string label, bool on, Store store) {
    Row row;
    row.kind = Row::Kind::Switch;
    row.label = std::move(label);
    row.current = on ? 1 : 0;
    row.store = std::move(store);
    return row;
}

// Le libellé mène à une page ; à sa droite, l'interrupteur agit sans l'ouvrir.
inline Row switchLink(std::string label, bool on, Store store, Action open) {
    Row row = toggle(std::move(label), on, std::move(store));
    row.kind = Row::Kind::SwitchLink;
    row.action = std::move(open);
    return row;
}

inline Row choice(std::string label, std::vector<std::string> options, int current, Store store) {
    Row row;
    row.kind = Row::Kind::Choice;
    row.label = std::move(label);
    row.options = std::move(options);
    row.current = current;
    row.store = std::move(store);
    return row;
}

struct Shortcut {
    std::string label;
    Action action;
};

// Des boutons côte à côte, sous un même libellé.
inline Row shortcuts(std::string label, std::vector<Shortcut> all) {
    Row row = choice(std::move(label), {}, -1, {});
    for (Shortcut& each : all) {
        row.options.push_back(std::move(each.label));
        row.taps.push_back(std::move(each.action));
    }
    return row;
}

inline Row slider(std::string label, std::string value, Range range, int current, Store store) {
    Row row;
    row.kind = Row::Kind::Slider;
    row.label = std::move(label);
    row.value = std::move(value);
    row.range = range;
    row.current = current;
    row.store = std::move(store);
    return row;
}

// `store` reçoit l'indice de la couleur choisie.
inline Row palette(std::vector<std::uint32_t> colors, std::uint32_t current, Store store) {
    Row row;
    row.kind = Row::Kind::Palette;
    row.current = -1;
    for (std::size_t i = 0; i < colors.size(); ++i) {
        if (colors[i] == current) row.current = static_cast<int>(i);
    }
    row.colors = std::move(colors);
    row.store = std::move(store);
    return row;
}

// Une couleur en grand, avec son code.
inline Row preview(std::uint32_t color, std::string code) {
    Row row;
    row.kind = Row::Kind::Preview;
    row.swatch = color;
    row.value = std::move(code);
    return row;
}

// Une image à chercher, avec le point où Helix cliquera.
inline Row picture(const Picture& image, std::optional<Point> clickAt) {
    Row row;
    row.kind = Row::Kind::Picture;
    row.picture = &image;
    row.showsClick = clickAt.has_value();
    row.clickAt = clickAt.value_or(Point{});
    return row;
}

inline Row button(std::string label, Action action) {
    Row row;
    row.kind = Row::Kind::Button;
    row.label = std::move(label);
    row.action = std::move(action);
    return row;
}

inline Row dangerButton(std::string label, std::string confirm, Action action) {
    Row row = button(std::move(label), std::move(action));
    row.confirm = std::move(confirm);
    return row;
}

}  // namespace helix::menu
