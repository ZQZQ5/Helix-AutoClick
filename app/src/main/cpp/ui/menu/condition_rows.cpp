#include "ui/menu/condition_rows.h"

#include "ui/menu/color_page.h"
#include "ui/menu/number_page.h"
#include "ui/painter.h"

namespace helix::menu {
namespace {

// Modifie cette condition dans la configuration reçue ; sans effet si elle a disparu entre-temps.
template <class Change>
auto onCondition(const ConditionRef& ref, Change change) {
    return [ref, change](Config& next, auto... value) {
        if (ScreenCondition* condition = next.find(ref)) change(*condition, value...);
    };
}

struct Context {
    std::vector<Row>& rows;
    const UiState& state;
    Navigator& navigator;
    Actions& actions;
    const ConditionRef& ref;
    const ScreenCondition& watch;
    const Strings& t;

    // Sous un curseur, le clic suit ce qui est trouvé. Dans un scénario, ce sont les actions qui cliquent.
    bool clicks() const { return ref.scenario == 0; }
    void test() const {
        rows.push_back(button(t(Text::TestWatch), [&a = actions, r = ref] { a.testWatch(r); }));
    }
};

void addColor(const Context& c) {
    std::vector<Row>& rows = c.rows;
    const Strings& t = c.t;
    const ScreenCondition& color = c.watch;
    // Copiés ou nommés un à un : ces actions survivent à `c`.
    const ConditionRef ref = c.ref;
    Navigator& navigator = c.navigator;
    Actions& actions = c.actions;
    Row watched = link(t(Text::WatchedColor), hexCode(color.rgb), [&navigator, ref] {
        navigator.push(std::make_unique<ColorPage>(ColorSpec{
            Text::WatchedColor,
            [ref](const Config& config) {
                const ScreenCondition* condition = config.find(ref);
                return condition ? condition->rgb : 0;
            },
            onCondition(ref, [](ScreenCondition& s, std::uint32_t rgb) { s.choose(rgb); }),
            {}}));
    });
    watched.swatch = color.rgb;
    rows.push_back(std::move(watched));
    // Les deux façons de la changer : sans rien viser, ou à la pipette.
    if (c.clicks()) {
        rows.push_back(button(t(Text::TakeColor), [&actions, id = ref.cursor] { actions.takeColorUnder(id); }));
    } else {
        rows.push_back(note(t(Text::SpotNote)));
    }
    rows.push_back(button(t(Text::PickColor), [&actions, ref] { actions.openColorPicker(ref); }));
    rows.push_back(slider(
        t(Text::Tolerance), t.percent(color.tolerance), {0, 100, 1}, color.tolerance,
        onCondition(ref, [](ScreenCondition& s, int percent) { s.tolerance = percent; })));
}

void addImage(const Context& c) {
    std::vector<Row>& rows = c.rows;
    const UiState& state = c.state;
    const Strings& t = c.t;
    const ScreenCondition& watch = c.watch;
    const ConditionRef ref = c.ref;
    Actions& actions = c.actions;
    const Picture* image = state.pictures ? state.pictures->find(watch.image) : nullptr;
    const auto choose = [&actions, ref] { actions.chooseImage(ref); };
    if (!image) {
        rows.push_back(button(t(Text::ChooseImage), choose));
        rows.push_back(note(t(c.clicks() ? Text::NoImageYet : Text::NothingYet)));
        return;
    }
    const bool clicksThere = watch.clicksOnTarget();
    rows.push_back(picture(*image, clicksThere ? std::optional(watch.clickAt) : std::nullopt));
    if (c.clicks()) rows.push_back(note(t(clicksThere ? Text::ImageNote : Text::ImageGoneNote)));
    c.test();
    rows.push_back(button(t(Text::ChangeImage), choose));
    rows.push_back(slider(
        t(Text::Likeness), t.percent(watch.likeness), {kMinLikeness, 100, 1}, watch.likeness,
        onCondition(ref, [](ScreenCondition& s, int percent) { s.likeness = percent; })));
}

void addText(const Context& c) {
    std::vector<Row>& rows = c.rows;
    const UiState& state = c.state;
    const Strings& t = c.t;
    const ScreenCondition& watch = c.watch;
    const ConditionRef ref = c.ref;
    Actions& actions = c.actions;
    const auto choose = [&actions, ref] { actions.chooseText(ref); };
    if (watch.text.empty()) {
        rows.push_back(button(t(Text::ChooseText), choose));
        rows.push_back(note(t(c.clicks() ? Text::NoTextYet : Text::NothingYet)));
        rows.push_back(note(t(Text::ReaderNote)));
        return;
    }
    rows.push_back(link(t(Text::ChosenText), t(Text::Quoted, watch.text), choose));
    if (watch.readsNumber || !numbersIn(watch.text).empty()) {
        rows.push_back(choice(
            t(Text::TextUse), {t(Text::TextUseWords), t(Text::TextUseNumber)}, watch.readsNumber ? 1 : 0,
            onCondition(ref, [](ScreenCondition& s, int number) { s.readsNumber = number != 0; })));
    }
    if (watch.readsNumber) {
        rows.push_back(numberRow(
            state, c.navigator, t.count(watch.limit),
            {Text::NumberLimit, Text::HintNumber, {}, {watch.limit, Unit::Milliseconds}, kMaxNumber,
             onCondition(ref, [](ScreenCondition& s, Duration limit) { s.limit = limit.ms; }), false}));
    }
    if (c.clicks()) {
        rows.push_back(note(t(watch.readsNumber        ? Text::NumberNote
                              : watch.clicksOnTarget() ? Text::TextNote
                                                       : Text::TextGoneNote)));
    } else if (watch.readsNumber) {
        rows.push_back(note(t(Text::NumberSpotNote)));
    }
    c.test();
    rows.push_back(note(t(Text::ReaderNote)));
}

}  // namespace

std::string summaryOf(const ScreenCondition& condition, const UiState& state) {
    const Strings& t = state.strings;
    switch (condition.target) {
        case Target::Color: return t(Text::SummaryColor);
        case Target::Image: return t(Text::SummaryImage);
        case Target::Text: break;
    }
    if (condition.readsNumber) return t(Text::SummaryNumber);
    return condition.text.empty() ? std::string(t(Text::SummaryText)) : t(Text::Quoted, condition.text);
}

std::vector<std::string> ruleNames(const ScreenCondition& condition, const UiState& state) {
    const Strings& t = state.strings;
    const bool text = condition.target == Target::Text;
    if (text && condition.readsNumber) return {t(Text::NumberFrom), t(Text::NumberUpTo)};
    if (text) return {t(Text::TextIs), t(Text::TextIsNot)};
    return {t(Text::ColorIs), t(Text::ColorIsNot)};
}

void addTargetRows(std::vector<Row>& rows, const UiState& state, Navigator& navigator, Actions& actions,
                   const ConditionRef& ref) {
    const ScreenCondition* watch = state.config.find(ref);
    if (!watch) return;
    const Context context{rows, state, navigator, actions, ref, *watch, state.strings};
    switch (watch->target) {
        case Target::Color: addColor(context); break;
        case Target::Image: addImage(context); break;
        case Target::Text: addText(context); break;
    }
}

}  // namespace helix::menu
