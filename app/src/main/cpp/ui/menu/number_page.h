#pragma once

#include <functional>
#include <string>
#include <vector>

#include "ui/menu/page.h"

namespace helix::menu {

inline const std::vector<Unit> kAllUnits{Unit::Milliseconds, Unit::Seconds, Unit::Minutes,
                                         Unit::Hours};

struct NumberSpec {
    Text title;
    Text hint;                // Sous la valeur : ce que veut dire 0, ou une précision.
    std::vector<Unit> units;  // Vide : un nombre entier, rangé tel quel dans Duration::ms.
    Duration value;
    std::int64_t max = kMaxDurationMs;
    std::function<void(Config&, Duration)> store;
    bool countsClicks = true;  // Sans unité : écrire « clics » après ce nombre.
};

// Une ligne qui montre `shown` et ouvre le clavier.
Row numberRow(const UiState& state, Navigator& navigator, std::string shown, NumberSpec spec);

// Une attente dans une configuration, fixe ou au hasard ; vide si elle n'existe plus.
struct WaitRef {
    Duration* from = nullptr;
    Spread* spread = nullptr;
};
using FindWait = std::function<WaitRef(Config&)>;

// Les lignes d'une attente : sa valeur, puis « au hasard » et sa seconde borne.
void addWaitRows(std::vector<Row>& rows, const UiState& state, Navigator& navigator, Text title,
                 Text hint, const Duration& from, const Spread& spread, const FindWait& find);

// Retrouve le rythme à modifier dans une configuration ; nullptr s'il n'existe plus.
using FindTiming = std::function<Timing*(Config&)>;

// Les lignes d'un rythme, commun ou propre à un curseur.
void addTimingRows(std::vector<Row>& rows, const UiState& state, Navigator& navigator,
                   const Timing& timing, bool withInterval, bool withPress,
                   const FindTiming& find);

// Saisie d'une valeur sur un grand clavier.
class NumberPage final : public Page, private Body {
public:
    // Zones tactiles : les chiffres valent leur propre valeur.
    enum Zone : int { kSeparator = 10, kBackspace = 11, kConfirm = 12, kFirstUnit = 20 };

    NumberPage(Navigator& navigator, const Strings& strings, NumberSpec spec);

    std::string title(const UiState& state) const override { return state.strings(spec_.title); }
    Body* body() override { return this; }

    const std::string& input() const { return input_; }

private:
    struct Areas;

    Size size(Size room) const override;
    std::vector<Body::Zone> zones(Rect area, float u) const override;
    void draw(const Painter& painter, Rect area, int pressed, const UiState& state) override;
    void tap(int zone, const UiState& state) override;

    static Areas areas(Rect area, float u);
    void drawValue(const Painter& painter, Rect box, const UiState& state) const;
    void drawKey(const Painter& painter, const Body::Zone& zone, bool pressed,
                 const UiState& state) const;

    // Une durée est en millisecondes entières : pas de décimales dans cette unité.
    bool allowsDecimals() const { return !spec_.units.empty() && unit_ != Unit::Milliseconds; }
    std::size_t maxDigits() const;
    void typeDigit(int digit);
    void typeSeparator(char separator);
    void erase();
    void confirm(const UiState& state);

    Navigator& navigator_;
    NumberSpec spec_;
    std::string input_;
    Unit unit_;
    bool replace_ = true;  // La première touche remplace la valeur affichée.
};

}  // namespace helix::menu
