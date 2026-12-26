#include "ui/menu/number_page.h"

#include "ui/icons.h"
#include "ui/menu/segments.h"

namespace helix::menu {
namespace {

// Cotes en dp.
constexpr float kWidth = 340;
constexpr float kWideWidth = 600;
constexpr float kDisplay = 66;
constexpr float kUnits = 42;
constexpr float kHint = 34;
constexpr float kKeys = 200;
constexpr float kKeyInset = 3;  // Vide autour d'une touche, dans sa zone.
constexpr float kConfirmHeight = 48;
constexpr float kGap = 10;
constexpr float kColumnGap = 20;
constexpr float kTall = kDisplay + kUnits + kHint + kKeys + kGap + kConfirmHeight + kPadding;
constexpr float kShort = 4 + kKeys + kPadding;  // Clavier à droite de la valeur.

constexpr std::size_t kMaxDigits = 6;
constexpr std::size_t kMaxDecimals = 3;

}  // namespace

Row numberRow(const UiState& state, Navigator& navigator, std::string shown, NumberSpec spec) {
    std::string label = state.strings(spec.title);
    return link(std::move(label), std::move(shown),
                [strings = state.strings, &navigator, spec = std::move(spec)] {
                    navigator.push(std::make_unique<NumberPage>(navigator, strings, spec));
                });
}

namespace {

// Garde les bornes dans l'ordre où la page les montre : de la plus courte à la plus longue.
void sortBounds(const WaitRef& wait) {
    if (wait.spread->on && wait.spread->upTo.ms < wait.from->ms) {
        std::swap(*wait.from, wait.spread->upTo);
    }
}

}  // namespace

void addWaitRows(std::vector<Row>& rows, const UiState& state, Navigator& navigator, Text title,
                 Text hint, const Duration& from, const Spread& spread, const FindWait& find) {
    const Strings& t = state.strings;
    rows.push_back(numberRow(state, navigator, t.duration(from),
                             {title, hint, kAllUnits, from, kMaxDurationMs,
                              [find](Config& next, Duration value) {
                                  const WaitRef wait = find(next);
                                  if (!wait.from) return;
                                  *wait.from = value;
                                  sortBounds(wait);
                              }}));
    rows.push_back(toggle(t(Text::Random), spread.on, [find](Config& next, int on) {
        const WaitRef wait = find(next);
        if (!wait.from) return;
        wait.spread->on = on != 0;
        if (!wait.spread->on || wait.spread->upTo.ms > wait.from->ms) return;
        // Une première borne utile : le double, dans la même unité.
        wait.spread->upTo = {std::min(wait.from->ms * 2, kMaxDurationMs), wait.from->unit};
        if (wait.spread->upTo.ms < 100) wait.spread->upTo = {100, Unit::Milliseconds};
    }));
    if (!spread.on) return;
    rows.push_back(numberRow(state, navigator, t.duration(spread.upTo),
                             {Text::UpTo, Text::HintUpTo, kAllUnits, spread.upTo, kMaxDurationMs,
                              [find](Config& next, Duration value) {
                                  const WaitRef wait = find(next);
                                  if (!wait.from) return;
                                  wait.spread->upTo = value;
                                  sortBounds(wait);
                              }}));
}

void addTimingRows(std::vector<Row>& rows, const UiState& state, Navigator& navigator,
                   const Timing& timing, bool withInterval, bool withPress,
                   const FindTiming& find) {
    const Strings& t = state.strings;
    if (withInterval) {
        addWaitRows(rows, state, navigator, Text::Interval, Text::HintInterval, timing.interval,
                    timing.intervalSpread, [find](Config& next) {
                        Timing* target = find(next);
                        return target ? WaitRef{&target->interval, &target->intervalSpread}
                                      : WaitRef{};
                    });
    }
    if (withPress) {
        NumberSpec press{Text::PressDuration, Text::HintPress, {Unit::Milliseconds, Unit::Seconds},
                         timing.press, kMaxPressMs, {}};
        press.store = [find](Config& next, Duration value) {
            if (Timing* target = find(next)) target->press = value;
        };
        rows.push_back(numberRow(
            state, navigator,
            timing.press.ms == 0 ? t(Text::Automatic) : t.duration(timing.press),
            std::move(press)));
    }

    NumberSpec count{Text::ClickCount, Text::HintCount, {}, {timing.clickLimit, Unit::Milliseconds},
                     kMaxClickLimit, {}};
    count.store = [find](Config& next, Duration value) {
        if (Timing* target = find(next)) target->clickLimit = value.ms;
    };
    rows.push_back(numberRow(state, navigator,
                             timing.clickLimit == 0 ? std::string(t(Text::Unlimited))
                                                    : std::to_string(timing.clickLimit),
                             std::move(count)));
}

NumberPage::NumberPage(Navigator& navigator, const Strings& strings, NumberSpec spec)
    : navigator_(navigator), spec_(std::move(spec)), input_(strings.number(spec_.value)),
      unit_(spec_.value.unit) {}

// --- Mise en page -----------------------------------------------------------------------------

struct NumberPage::Areas {
    Rect display;
    Rect units;
    Rect hint;
    Rect keys;
    Rect confirm;
};

Size NumberPage::size(Size room) const {
    // En paysage, le clavier passe à droite de la valeur.
    if (room.w > room.h && room.h < kTall) return {kWideWidth, kShort};
    return {kWidth, kTall};
}

NumberPage::Areas NumberPage::areas(Rect area, float u) {
    const bool twoColumns = area.w > area.h;
    const float inner = area.w - 2 * kPadding * u;
    const float column = twoColumns ? (inner - kColumnGap * u) / 2 : inner;
    const float x = area.x + kPadding * u;
    const float bottom = area.bottom() - kPadding * u;

    Areas a;
    a.display = {x, area.y, column, kDisplay * u};
    a.units = {x, a.display.bottom(), column, kUnits * u};
    a.hint = {x, a.units.bottom(), column, kHint * u};
    a.confirm = {x, bottom - kConfirmHeight * u, column, kConfirmHeight * u};
    // Débordent d'un vide de touche, pour que leurs bords visibles s'alignent sur le reste.
    const float gap = kKeyInset * u;
    const Point corner = twoColumns ? Point{x + column + kColumnGap * u, bottom + gap - kKeys * u}
                                    : Point{x, a.hint.bottom()};
    a.keys = {corner.x - gap, corner.y, column + 2 * gap, kKeys * u};
    return a;
}

std::vector<Body::Zone> NumberPage::zones(Rect area, float u) const {
    const Areas a = areas(area, u);
    std::vector<Body::Zone> zones;
    const int units = static_cast<int>(spec_.units.size());
    for (int i = 0; i < units; ++i) zones.push_back({kFirstUnit + i, cell(a.units, units, 1, i)});
    constexpr int kOrder[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, kSeparator, 0, kBackspace};
    for (int i = 0; i < 12; ++i) zones.push_back({kOrder[i], cell(a.keys, 3, 4, i)});
    zones.push_back({kConfirm, a.confirm});
    return zones;
}

// --- Dessin -----------------------------------------------------------------------------------

void NumberPage::draw(const Painter& painter, Rect area, int pressed, const UiState& state) {
    const float u = painter.u;
    const Areas a = areas(area, u);
    // Sans unités à choisir, la valeur prend leur place.
    Rect value = a.display;
    if (spec_.units.empty()) value.h += a.units.h;
    drawValue(painter, value, state);
    if (!spec_.units.empty()) {
        std::vector<std::string> labels;
        int selected = -1;
        for (const Unit unit : spec_.units) {
            if (unit == unit_) selected = static_cast<int>(labels.size());
            labels.push_back(unitLabel(unit));
        }
        drawSegments(painter, a.units, static_cast<int>(labels.size()), labels, selected,
                     pressed - kFirstUnit);
    }
    // Au-delà du maximum la valeur sera réduite : autant le dire avant de valider.
    const bool tooLong = parseDuration(input_, unit_).ms > spec_.max;
    const std::string hint =
        tooLong ? state.strings(Text::HintMax, state.strings.duration({spec_.max, unit_}))
                : std::string(state.strings(spec_.hint));
    painter.label(hint, theme::body(13 * painter.su), a.hint, theme::kTextDim,
                  Align::Center);
    for (const Body::Zone& zone : zones(area, u)) {
        if (zone.id < kConfirm) drawKey(painter, zone, zone.id == pressed, state);
    }
    painter.primary(a.confirm, state.strings(Text::Confirm), 15.7f, pressed == kConfirm);
}

// Le nombre en grand, son unité à côté, centrés ensemble.
void NumberPage::drawValue(const Painter& painter, Rect box, const UiState& state) const {
    TextEngine& text = painter.text;
    const std::string number = input_.empty() ? "0" : input_;
    const std::string suffix = !spec_.units.empty() ? unitLabel(unit_)
                               : spec_.countsClicks ? std::string(state.strings(Text::Clicks))
                                                    : std::string();
    const TextStyle small = theme::body(18 * painter.su);
    const float gap = suffix.empty() ? 0 : 9 * painter.u;
    const float suffixW = suffix.empty() ? 0 : text.mask(suffix, small).advance;

    TextStyle big = theme::display(38 * painter.su);
    const float room = box.w - gap - suffixW;
    big.size *= std::min(1.f, room / text.mask(number, big).advance);
    const float numberW = text.mask(number, big).advance;

    const float x = box.center().x - (numberW + gap + suffixW) / 2;
    const float base = box.center().y + 0.342f * big.size;
    text.draw(painter.canvas, number, big, {x, base}, replace_ ? theme::kBlueHigh : theme::kText);
    if (!suffix.empty()) {
        text.draw(painter.canvas, suffix, small, {x + numberW + gap, base}, theme::kTextDim);
    }
}

void NumberPage::drawKey(const Painter& painter, const Body::Zone& zone, bool pressed,
                         const UiState& state) const {
    const float u = painter.u;
    const bool enabled = zone.id != kSeparator || allowsDecimals();
    painter.canvas.roundRect(zone.rect.inset(kKeyInset * u), theme::kRadiusMd * u,
                             pressed && enabled ? theme::kSurface3 : theme::kSurface2);
    if (zone.id == kBackspace) {
        icons::backspace(painter.canvas, zone.rect.center(), u, theme::kTextDim);
        return;
    }
    const std::string label = zone.id == kSeparator
                                  ? std::string(1, state.strings.decimalSeparator())
                                  : std::to_string(zone.id);
    painter.label(label, theme::strong(19 * painter.su), zone.rect,
                  theme::kText.fade(enabled ? 1.f : 0.22f), Align::Center);
}

// --- Saisie -----------------------------------------------------------------------------------

void NumberPage::tap(int zone, const UiState& state) {
    const char separator = state.strings.decimalSeparator();
    if (zone >= kFirstUnit) {
        unit_ = spec_.units[static_cast<std::size_t>(zone - kFirstUnit)];
        if (!allowsDecimals()) input_ = input_.substr(0, input_.find(separator));
    } else if (zone == kConfirm) {
        confirm(state);
    } else if (zone == kBackspace) {
        erase();
    } else if (zone == kSeparator) {
        typeSeparator(separator);
    } else {
        typeDigit(zone);
    }
}

// Une saisie ne contient que des chiffres et un séparateur : un octet par caractère.
void NumberPage::erase() {
    if (replace_) input_.clear();
    if (!input_.empty()) input_.pop_back();
    replace_ = false;
}

void NumberPage::typeSeparator(char separator) {
    if (!allowsDecimals()) return;
    if (replace_) input_.clear();
    replace_ = false;
    if (input_.find(separator) != std::string::npos) return;
    if (input_.empty()) input_ = "0";
    input_ += separator;
}

std::size_t NumberPage::maxDigits() const {
    return spec_.units.empty() ? std::to_string(spec_.max).size() : kMaxDigits;
}

void NumberPage::typeDigit(int digit) {
    if (replace_ || input_ == "0") input_.clear();
    replace_ = false;
    const auto separator = input_.find_first_not_of("0123456789");
    const bool full = separator == std::string::npos ? input_.size() >= maxDigits()
                                                     : input_.size() - separator > kMaxDecimals;
    if (!full) input_ += static_cast<char>('0' + digit);
}

void NumberPage::confirm(const UiState& state) {
    Duration value = parseDuration(input_, unit_);
    value.ms = std::min(value.ms, spec_.max);
    navigator_.edit(state, [&](Config& next) { spec_.store(next, value); }, true);
    navigator_.pop();
}

}  // namespace helix::menu
