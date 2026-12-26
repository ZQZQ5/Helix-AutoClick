#include "ui/menu/cursor_page.h"

#include "ui/menu/color_page.h"
#include "ui/menu/condition_rows.h"
#include "ui/menu/number_page.h"
#include "ui/painter.h"

namespace helix::menu {
namespace {

// Modifie ce curseur dans la configuration reçue ; sans effet s'il a disparu entre-temps.
template <class Change>
auto onCursor(int id, Change change) {
    return [id, change](Config& next, auto... value) {
        if (Cursor* cursor = next.find(id)) change(*cursor, value...);
    };
}

std::vector<int> possibleLeaders(const Config& config, int id) {
    std::vector<int> leaders;
    for (const Cursor& other : config.cursors) {
        if (config.canLink(id, other.id)) leaders.push_back(other.id);
    }
    return leaders;
}

// Le curseur suivi gardé en mémoire peut, depuis, s'être mis à suivre celui-ci : on revérifie.
void setTrigger(Config& next, int id, Trigger trigger) {
    Cursor* cursor = next.find(id);
    if (!cursor) return;
    const bool links = trigger == Trigger::After || trigger == Trigger::Before;
    if (links && !next.canLink(id, cursor->linkedTo)) {
        const std::vector<int> leaders = possibleLeaders(next, id);
        if (leaders.empty()) return;  // Personne à suivre : la page dit pourquoi rien ne change.
        cursor->linkedTo = leaders.front();
    }
    cursor->trigger = trigger;
}

// Le rythme propre à ce curseur. S'il suivait le rythme commun, il en part, pour n'avoir à changer
// que ce qui diffère. nullptr s'il a disparu entre-temps.
Timing* ownTimingOf(Config& next, int id) {
    Cursor* cursor = next.find(id);
    if (!cursor) return nullptr;
    if (!cursor->ownTiming) cursor->timing = next.timing;
    cursor->ownTiming = true;
    return &cursor->timing;
}

// Son nombre de clics recommence tant que l'écran le permet.
bool inRounds(const Cursor& cursor, const UiState& state) {
    return cursor.watch.active() && cursor.watch.again && state.canCapture &&
           state.config.timingOf(cursor).clickLimit > 0;
}

}  // namespace

std::vector<Row> CursorPage::rows(const UiState& state) {
    const Cursor& cursor = *state.config.find(id_);
    const Strings& t = state.strings;
    std::vector<Row> rows;

    Row enabled = toggle(t(Text::CursorEnabled), cursor.enabled,
                         onCursor(id_, [](Cursor& c, int on) { c.enabled = on != 0; }));
    enabled.mark = markOf(cursor, state.config);
    rows.push_back(std::move(enabled));

    // Pour un curseur qui suit une image ou un texte, cela passe avant tout le reste.
    const bool watchFirst = cursor.watch.seeksImage() || cursor.watch.seeksText();
    if (watchFirst) addWatch(rows, cursor, state);
    addTrigger(rows, cursor, state);
    addTiming(rows, cursor, state);
    addMotion(rows, cursor, state);
    if (!cursor.swipes()) addMethod(rows, cursor, state);  // Un bouton ne sait pas glisser.
    if (!watchFirst) addWatch(rows, cursor, state);
    addAppearance(rows, cursor, state);
    if (state.config.cursors.size() > 1) {
        rows.push_back(dangerButton(t(Text::DeleteCursor), t(Text::DeleteAgain),
                                    [this] { actions_.removeCursor(id_); }));
    }
    return rows;
}

void CursorPage::addTrigger(std::vector<Row>& rows, const Cursor& cursor, const UiState& state) {
    const Strings& t = state.strings;
    rows.push_back(section(t(Text::WhenToClick)));
    std::vector<std::string> triggers{t(Text::TriggerInterval), t(Text::TriggerAfter), t(Text::TriggerBefore)};
    // Seulement quand cela a un sens : les autres n'ont pas à s'y perdre.
    if (!state.config.scenarios.empty() || cursor.trigger == Trigger::Scenario) {
        triggers.push_back(t(Text::TriggerScenario));
    }
    rows.push_back(choice(t(Text::TriggerLabel), std::move(triggers), static_cast<int>(cursor.trigger),
                          [id = id_](Config& next, int trigger) {
                              setTrigger(next, id, static_cast<Trigger>(trigger));
                          }));
    if (cursor.trigger == Trigger::Scenario) {
        const int number = state.config.numberOfScenario(state.config.scenarioOf(id_));
        rows.push_back(note(number > 0 ? t(Text::PlayedBy, std::to_string(number)) : t(Text::PlayedByNone)));
        return;
    }
    const std::vector<int> leaders = possibleLeaders(state.config, id_);
    if (leaders.empty()) rows.push_back(note(t(Text::NobodyToFollow)));
    if (!cursor.linked() || leaders.empty()) return;

    std::vector<std::string> numbers;
    int followed = -1;
    for (const int leader : leaders) {
        if (leader == cursor.linkedTo) followed = static_cast<int>(numbers.size());
        numbers.push_back(std::to_string(state.config.numberOf(leader)));
    }
    const bool before = cursor.trigger == Trigger::Before;
    rows.push_back(choice(t(before ? Text::PrecededCursor : Text::FollowedCursor), std::move(numbers), followed,
                          onCursor(id_, [leaders](Cursor& c, int i) {
                              c.linkedTo = leaders[static_cast<std::size_t>(i)];
                          })));
    if (const Cursor* leader = state.config.find(cursor.linkedTo); leader && !leader->enabled) {
        const std::string number = std::to_string(state.config.numberOf(leader->id));
        rows.push_back(note(t(Text::FollowedIsOff, number)));
    }
    if (before) rows.push_back(note(t(Text::BeforeNote)));
    addWaitRows(rows, state, navigator_, Text::FollowDelay, before ? Text::HintDelayBefore : Text::HintDelay,
                cursor.linkDelay,
                cursor.linkSpread, [id = id_](Config& next) {
                    Cursor* c = next.find(id);
                    return c ? WaitRef{&c->linkDelay, &c->linkSpread} : WaitRef{};
                });
}

void CursorPage::addTiming(std::vector<Row>& rows, const Cursor& cursor, const UiState& state) {
    const Strings& t = state.strings;
    rows.push_back(section(t(Text::TimingSection)));
    rows.push_back(toggle(t(Text::FollowShared), !cursor.ownTiming,
                          [id = id_](Config& next, int follow) {
                              if (follow) {
                                  if (Cursor* c = next.find(id)) c->ownTiming = false;
                              } else {
                                  ownTimingOf(next, id);
                              }
                          }));
    // Celui qu'il suit vraiment, commun ou non : changer une valeur suffit à le rendre propre au
    // curseur. Un suiveur clique quand l'autre a cliqué : un intervalle n'aurait pas de sens.
    addTimingRows(rows, state, navigator_, state.config.timingOf(cursor),
                  !cursor.linked(), !cursor.swipes(),
                  [id = id_](Config& next) { return ownTimingOf(next, id); });
    if (cursor.trigger == Trigger::Scenario) {
        rows.pop_back();  // Le nombre de clics : c'est l'action du scénario qui le dit.
        return;
    }
    // La dernière ligne, le nombre de clics, est alors une série et non un total.
    if (inRounds(cursor, state)) rows.back().value = t(Text::AtATime, rows.back().value);
}

void CursorPage::addMotion(std::vector<Row>& rows, const Cursor& cursor, const UiState& state) {
    const Strings& t = state.strings;
    rows.push_back(section(t(Text::Motion)));
    rows.push_back(choice(
        t(Text::MotionLabel), {t(Text::MotionTap), t(Text::MotionSwipe)},
        static_cast<int>(cursor.motion),
        onCursor(id_, [](Cursor& c, int motion) { c.setMotion(static_cast<Motion>(motion)); })));
    if (!cursor.swipes()) return;
    const auto addTime = [&](Text label, Text hint, const Duration& value, auto store) {
        rows.push_back(numberRow(state, navigator_,
                                 value.ms == 0 ? std::string(t(Text::NoHold)) : t.duration(value),
                                 {label, hint, {Unit::Milliseconds, Unit::Seconds}, value,
                                  kMaxPressMs, onCursor(id_, store)}));
    };
    // Dans l'ordre où le doigt les vit.
    addTime(Text::HoldStart, Text::HintHoldStart, cursor.holdStart,
            [](Cursor& c, Duration time) { c.holdStart = time; });
    addTime(Text::SwipeTime, Text::HintSwipe, cursor.swipeTime, [](Cursor& c, Duration time) {
        time.ms = std::max(time.ms, kMinSwipeMs);
        c.swipeTime = time;
    });
    addTime(Text::HoldEnd, Text::HintHoldEnd, cursor.holdEnd,
            [](Cursor& c, Duration time) { c.holdEnd = time; });
    rows.push_back(note(t(Text::SwipeNote)));
}

void CursorPage::addMethod(std::vector<Row>& rows, const Cursor& cursor, const UiState& state) {
    const Strings& t = state.strings;
    rows.push_back(section(t(Text::Method)));
    rows.push_back(choice(
        t(Text::MethodLabel), {t(Text::MethodFinger), t(Text::MethodDirect)},
        static_cast<int>(cursor.method),
        onCursor(id_, [](Cursor& c, int method) { c.method = static_cast<ClickMethod>(method); })));
    if (cursor.method == ClickMethod::Direct) rows.push_back(note(t(Text::MethodNote)));
}

void CursorPage::addWatch(std::vector<Row>& rows, const Cursor& cursor, const UiState& state) {
    const Strings& t = state.strings;
    const ScreenCondition& watch = cursor.watch;
    rows.push_back(section(t(Text::ScreenCondition)));
    if (!state.canCapture) {
        rows.push_back(note(t(Text::ColorNeedsNewerAndroid)));
        return;
    }
    std::vector<std::string> rules = ruleNames(watch, state);
    rules.insert(rules.begin(), std::string(t(Text::ColorOff)));
    rows.push_back(choice(
        t(Text::ColorRuleLabel), std::move(rules), static_cast<int>(watch.rule),
        onCursor(id_, [](Cursor& c, int rule) { c.watch.rule = static_cast<ScreenRule>(rule); })));
    if (!watch.active()) return;
    rows.push_back(choice(
        t(Text::TargetLabel), {t(Text::TargetColor), t(Text::TargetImage), t(Text::TargetText)},
        static_cast<int>(watch.target),
        onCursor(id_, [](Cursor& c, int target) { c.watch.target = static_cast<Target>(target); })));
    addTargetRows(rows, state, navigator_, actions_, ConditionRef::ofCursor(id_));

    rows.push_back(toggle(t(Text::Recheck), watch.recheck,
                          onCursor(id_, [](Cursor& c, int on) { c.watch.recheck = on != 0; })));
    rows.push_back(note(t(Text::RecheckNote)));
    if (watch.recheck || inRounds(cursor, state)) {
        rows.push_back(numberRow(
            state, navigator_, t.duration(watch.settle),
            {Text::Settle, Text::HintSettle, {Unit::Milliseconds, Unit::Seconds}, watch.settle,
             kMaxDurationMs, onCursor(id_, [](Cursor& c, Duration wait) { c.watch.settle = wait; })}));
        rows.push_back(note(t(Text::SettleNote)));
    }
    // Le nombre de clics est alors celui de l'action, ou il ne s'arrête déjà jamais.
    if (cursor.trigger == Trigger::Scenario || state.config.timingOf(cursor).clickLimit == 0) return;
    const bool text = watch.target == Target::Text;
    rows.push_back(toggle(t(text                             ? Text::AgainWhileSo
                            : watch.rule == ScreenRule::Is ? Text::AgainWhileThere
                                                           : Text::AgainWhileGone),
                          watch.again,
                          onCursor(id_, [](Cursor& c, int on) { c.watch.again = on != 0; })));
    rows.push_back(note(t(Text::AgainNote)));
}

void CursorPage::addAppearance(std::vector<Row>& rows, const Cursor& cursor,
                               const UiState& state) {
    const Strings& t = state.strings;
    const auto store = onCursor(id_, [](Cursor& c, std::uint32_t tint) { c.tint = tint; });
    const std::vector<std::uint32_t> colors = tintPalette();

    rows.push_back(section(t(Text::Appearance)));
    Row tints = palette(colors, cursor.tint, [store, colors](Config& next, int i) {
        store(next, colors[static_cast<std::size_t>(i)]);
    });
    tints.zeroIsOriginal = true;
    const bool custom = tints.current < 0;
    rows.push_back(std::move(tints));

    Row other = link(t(Text::CustomColor), custom ? hexCode(cursor.tint) : "", [this, store] {
        navigator_.push(std::make_unique<ColorPage>(ColorSpec{
            Text::CursorTint, [id = id_](const Config& config) { return config.find(id)->tint; },
            store, [id = id_](const Config& config) { return markOf(*config.find(id), config); }}));
    });
    if (custom) other.swatch = cursor.tint;
    rows.push_back(std::move(other));
}

}  // namespace helix::menu
