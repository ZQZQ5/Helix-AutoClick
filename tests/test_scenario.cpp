// Les scénarios : quand ils jouent, dans quel ordre, et comment ils s'interrompent. Temps simulé, sauf le
// dernier test, qui passe par le thread du ClickEngine.

#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "engine/click_engine.h"
#include "engine/click_plan.h"
#include "engine/scenario_runner.h"
#include "support/check.h"

using namespace helix;
using namespace std::chrono_literals;

namespace {

using Time = ScenarioRunner::Time;

constexpr Size kScreen{1000, 2000};
constexpr std::uint32_t kRed = 0xFF0000;

Time at(std::int64_t ms) { return Time{} + 1h + Millis{ms}; }

ScreenCondition text(std::string words, ScreenRule rule = ScreenRule::Is) {
    ScreenCondition c;
    c.rule = rule;
    c.target = Target::Text;
    c.text = std::move(words);
    return c;
}

ScreenSample seen(int id, bool there, Point where = {500, 600}) {
    ScreenSample s;
    s.cursorId = id;
    s.score = there ? 1.f : 0.f;
    s.at = where;
    return s;
}

// Une config avec des curseurs 1 à 3, posés à 100, 200 et 300, et un scénario par appel à add().
struct Setting {
    Config config;

    Setting() {
        config.cursors.clear();
        config.nextCursorId = 1;
        for (int i = 1; i <= 3; ++i) {
            Cursor* cursor = config.addCursor({0.1f * static_cast<float>(i), 0.5f});
            cursor->ownTiming = true;
            cursor->timing.press = {10, Unit::Milliseconds};
        }
    }
    Scenario& add(std::vector<ScreenCondition> conditions, std::vector<Step> steps) {
        Scenario* scenario = config.addScenario();
        scenario->conditions = std::move(conditions);
        for (const Step& step : steps) config.addStep(scenario->id, step);
        return *scenario;
    }
    ScenarioPlans plans() const { return makeScenarios(config, kScreen); }
};

Step click(int cursor, std::int64_t times = 1, std::int64_t patience = 0) {
    return {StepKind::Cursor, cursor, times, {patience, Unit::Milliseconds}};
}
Step wait(std::int64_t ms) { return {StepKind::Wait, 0, 1, {ms, Unit::Milliseconds}}; }

// Un téléphone simulé : joue tout jusqu'à une heure donnée, et note chaque action en une lettre.
struct Player {
    ScenarioRunner runner{7};
    Time now = at(0);
    std::string log;                 // « 1 » : le curseur 1 ; « + » : cliquer dessus ; « C », « N », « S ».
    std::vector<Time> times;
    std::vector<Point> spots;
    std::map<int, bool> screen;      // Ce que montrent les captures, par numéro de condition.
    std::map<int, Point> places;
    bool looking = true;
    DirectResult direct = DirectResult::Clicked;

    explicit Player(const ScenarioPlans& plans) { runner.start(plans, now); }

    void capture() {
        std::vector<ScreenSample> samples;
        for (const auto& [id, there] : screen) {
            samples.push_back(seen(id, there, places.contains(id) ? places[id] : Point{500, 600}));
        }
        runner.setSamples(samples, now);
    }
    void note(char what, Point where = {}) {
        log += what;
        times.push_back(now);
        spots.push_back(where);
    }
    // Une capture toutes les 100 ms ; le reste à l'heure dite.
    void runUntil(std::int64_t end) {
        while (now < at(end)) {
            if (looking && (now - at(0)) % 100ms == 0ms) capture();
            for (int guard = 0; guard < 100; ++guard) {
                const auto move = runner.next(now, true);
                if (!move) break;
                if (move->stroke) {
                    note(move->stroke->cursorId > 0 ? static_cast<char>('0' + move->stroke->cursorId) : '+',
                         move->stroke->at);
                    runner.strokeDone(now + move->stroke->press);
                } else if (move->click) {
                    note('d', move->click->at);
                    runner.answerDirect(direct, now + 1ms);
                    direct = DirectResult::Clicked;
                } else {
                    note(move->kind == StepKind::Screenshot ? 'C' : move->kind == StepKind::Notify ? 'N' : 'S');
                    if (move->kind == StepKind::Stop) return;
                }
            }
            const auto due = runner.nextDue();
            CHECK(!due || due->at > now || due->finger);
            now += 1ms;
        }
    }
    std::string take() { return std::exchange(log, {}); }
};

}  // namespace

TEST(theFirstTrueScenarioPlaysItsActions) {
    Setting s;
    s.add({text("Récupérer")}, {{StepKind::ClickTarget}, wait(100), click(1), click(2, 2)});
    s.add({text("Fermer")}, {click(3)});
    Player p(s.plans());
    const int first = conditionId(1, 0), second = conditionId(2, 0);
    p.screen = {{first, false}, {second, false}};
    p.runUntil(1000);
    CHECK_EQ(p.take(), "");
    p.screen[second] = true;  // Seulement le second : ses actions à lui.
    p.runUntil(1200);
    CHECK_EQ(p.take(), "3");
    p.screen = {{first, true}, {second, true}};  // Les deux : le premier passe avant.
    p.places[first] = {123, 456};
    p.runUntil(2300);
    CHECK(p.log.starts_with("+122"));
    CHECK(p.spots[1] == (Point{123, 456}));          // Sur le texte trouvé.
    CHECK(p.times[2] - p.times[1] >= 100ms);         // L'attente demandée.
    CHECK(length(p.spots[2] - Point{100, 1000}) < 1);  // Puis le curseur, à sa place.
}

TEST(aLessImportantOneWaitsForTheAnswer) {
    Setting s;
    s.add({text("A")}, {click(1)});
    s.add({text("B")}, {click(2)});
    Player p(s.plans());
    p.looking = false;
    // Le second est vrai, mais le premier n'est pas encore lu : on attend.
    p.runner.setSamples({seen(conditionId(2, 0), true)}, p.now);
    p.runUntil(500);
    CHECK_EQ(p.take(), "");
    p.runner.setSamples({seen(conditionId(1, 0), false), seen(conditionId(2, 0), true)}, p.now);
    p.runUntil(600);
    CHECK_EQ(p.take(), "2");
    // Une lecture qui ne vient jamais ne bloque pas les autres pour toujours.
    Player blind(s.plans());
    blind.screen = {{conditionId(2, 0), true}};
    blind.runUntil(1900);
    CHECK_EQ(blind.take(), "");
    blind.runUntil(2200);
    CHECK_EQ(blind.take(), "2");
}

TEST(allOrJustOneCondition) {
    for (const bool any : {false, true}) {
        Setting s;
        Scenario& scenario = s.add({text("A"), text("B", ScreenRule::IsNot)}, {click(1)});
        scenario.match = any ? MatchKind::Any : MatchKind::All;
        const int a = conditionId(1, 0), b = conditionId(1, 1);
        for (const bool seesA : {false, true}) {
            for (const bool seesB : {false, true}) {
                Player p(s.plans());
                p.screen = {{a, seesA}, {b, seesB}};
                p.runUntil(300);
                CHECK_EQ(p.log.empty(), !(any ? seesA || !seesB : seesA && !seesB));
            }
        }
    }
    // Avec « une seule », ce qui n'a pas été trouvé ne se clique pas : on passe à la suite.
    Setting s;
    Scenario& scenario = s.add({text("A"), text("B")}, {{StepKind::ClickTarget}, click(1)});
    scenario.match = MatchKind::Any;
    Player p(s.plans());
    p.screen = {{conditionId(1, 0), false}, {conditionId(1, 1), true}};
    p.places[conditionId(1, 1)] = {77, 88};
    p.runUntil(300);
    CHECK(p.log.starts_with("+1") && p.spots[0] == (Point{77, 88}));
}

TEST(againWhileTrueOrEachTime) {
    Setting s;
    Scenario& scenario = s.add({text("A")}, {click(1)});
    scenario.rest = {300, Unit::Milliseconds};
    Player p(s.plans());
    const int a = conditionId(1, 0);
    p.screen = {{a, true}};
    p.runUntil(2000);
    CHECK(p.log.size() >= 4 && p.log.size() <= 7);  // Tant que c'est vrai, avec la pause entre deux.
    for (std::size_t i = 1; i < p.times.size(); ++i) CHECK(p.times[i] - p.times[i - 1] >= 300ms);

    scenario.eachTime = true;
    Player once(s.plans());
    once.screen = {{a, true}};
    once.runUntil(2000);
    CHECK_EQ(once.take(), "1");
    once.screen[a] = false;
    once.runUntil(2500);
    once.screen[a] = true;  // Elle réapparaît.
    once.runUntil(4000);
    CHECK_EQ(once.take(), "1");

    scenario.eachTime = false;
    scenario.limit = 3;
    Player limited(s.plans());
    limited.screen = {{a, true}};
    limited.runUntil(5000);
    CHECK_EQ(limited.take(), "111");
    CHECK(limited.runner.finished());
}

TEST(withoutConditionItFillsTheGaps) {
    Setting s;
    s.add({text("A")}, {click(1)});
    s.add({}, {click(2), wait(200)});  // Le « sinon ».
    Player p(s.plans());
    const int a = conditionId(1, 0);
    p.screen = {{a, false}};
    p.runUntil(1500);
    CHECK(!p.log.empty() && p.log.find('1') == std::string::npos);
    p.take();
    p.screen[a] = true;
    p.runUntil(3000);
    CHECK(p.log.find('1') != std::string::npos && p.log.find('2', p.log.find('1')) == std::string::npos);
    CHECK(!p.runner.finished());
}

TEST(aStepWaitsForWhatItsCursorSeeks) {
    Setting s;
    s.config.cursors[1].watch = text("OK");
    s.config.cursors[1].watch.settle = {300, Unit::Milliseconds};
    s.add({text("A")}, {click(1), click(2, 1, 1000), click(3)});
    const int a = conditionId(1, 0);
    Player p(s.plans());
    p.screen = {{a, true}, {2, false}};
    p.runUntil(500);
    CHECK_EQ(p.take(), "1");
    p.screen[2] = true;
    p.places[2] = {900, 1900};
    p.runUntil(700);
    CHECK_EQ(p.take(), "23");
    CHECK(p.spots[1] == (Point{900, 1900}));
    // Il était déjà à l'écran avant le clic : trop tôt pour le croire.
    Player early(s.plans());
    early.screen = {{a, true}, {2, true}};
    early.runUntil(250);
    CHECK_EQ(early.take(), "1");
    early.runUntil(600);
    CHECK_EQ(early.take(), "23");
    // Il ne vient jamais : la suite n'a pas lieu, et tout reprend du début.
    Player never(s.plans());
    never.screen = {{a, true}, {2, false}};
    never.runUntil(3500);
    CHECK_EQ(never.take(), "111");
}

TEST(otherActions) {
    Setting s;
    s.add({text("A")}, {{StepKind::Screenshot}, {StepKind::Notify}, click(1), {StepKind::Stop}, click(2)});
    Player p(s.plans());
    p.screen = {{conditionId(1, 0), true}};
    p.runUntil(3000);
    CHECK_EQ(p.log, "CN1S");
    CHECK(p.times[1] - p.times[0] >= 300ms);  // Rien ne change à l'écran avant que l'image soit prise.
}

TEST(swipesAndDirectClicks) {
    Setting s;
    Cursor& first = s.config.cursors[0];
    first.motion = Motion::Swipe;
    first.swipeBy = {0.2f, 0.1f};
    s.config.cursors[1].method = ClickMethod::Direct;
    s.add({}, {click(1), click(2, 2)});
    ScenarioRunner runner(3);
    runner.start(s.plans(), at(0));
    auto move = runner.next(at(0), true);
    CHECK(move && move->stroke && move->stroke->swipe);
    CHECK(length(move->stroke->swipe->to - Point{300, 1200}) < 1);
    CHECK(!runner.next(at(5), true));  // Une chose à la fois.
    runner.strokeDone(at(300));
    move = runner.next(at(301), true);
    CHECK(move && move->click && move->click->cursorId == 2 && runner.awaitsDirect(2) && !runner.awaitsDirect(1));
    runner.answerDirect(DirectResult::NothingThere, at(310));  // Aucun bouton : au doigt.
    move = runner.next(at(311), true);
    CHECK(move && move->stroke && move->stroke->cursorId == 2);
    runner.strokeDone(at(330));
    CHECK(!runner.next(at(331), true));  // Le second clic attend l'intervalle du curseur.
    CHECK(runner.nextDue() && runner.nextDue()->at >= at(430));
    // Sans réponse, on n'attend pas pour toujours.
    ScenarioRunner silent(3);
    s.config.scenarios[0].steps.erase(s.config.scenarios[0].steps.begin());
    silent.start(s.plans(), at(0));
    CHECK(silent.next(at(0), true)->click.has_value());
    CHECK(!silent.next(at(5000), true));
    silent.next(at(6001), true);
    CHECK(!silent.awaitsDirect(2) || silent.nextDue());
}

TEST(aTouchOnlyDelaysTheAction) {
    Setting s;
    s.add({text("A")}, {click(1), click(2)});
    ScenarioRunner runner(3);
    runner.start(s.plans(), at(0));
    runner.setSamples({seen(conditionId(1, 0), true)}, at(0));
    CHECK(!runner.next(at(0), false));  // L'écran n'est pas libre pour un doigt.
    CHECK(runner.nextDue() && runner.nextDue()->finger);
    CHECK(runner.next(at(10), true)->stroke->cursorId == 1);
    runner.strokeCancelled(at(500));
    CHECK(!runner.next(at(20), true));
    CHECK(runner.next(at(500), true)->stroke->cursorId == 1);  // Refait, puis la suite.
    runner.strokeDone(at(510));
    CHECK(runner.next(at(520), true)->stroke->cursorId == 2);
}

TEST(changingAScenarioWhileItRuns) {
    Setting s;
    s.add({text("A")}, {click(1), wait(500), click(2)});
    s.add({text("B")}, {click(3)});
    const int a = conditionId(1, 0), b = conditionId(2, 0);
    Player p(s.plans());
    p.screen = {{a, true}, {b, false}};
    p.runUntil(100);
    CHECK_EQ(p.take(), "1");
    // Un autre change : celui-ci continue.
    s.config.scenarios[1].limit = 5;
    p.runner.update(s.plans(), p.now);
    p.runUntil(700);
    CHECK_EQ(p.take(), "2");
    // Le sien change, pendant l'attente : il s'arrête là.
    p.runUntil(1400);
    CHECK_EQ(p.take(), "1");
    p.screen[a] = false;
    s.config.scenarios[0].steps[1].wait = {100, Unit::Milliseconds};
    p.runner.update(s.plans(), p.now);
    p.runUntil(2500);
    CHECK_EQ(p.take(), "");
    // Un autre texte : l'ancienne lecture ne vaut plus rien.
    p.screen[a] = true;
    p.runner.setSamples({seen(a, true)}, p.now);
    s.config.scenarios[0].conditions[0].text = "Autre";
    p.runner.update(s.plans(), p.now + 1ms);
    CHECK(!p.runner.next(p.now + 60ms, true));
    // Ce qu'il avait déjà fait ne compte plus.
    Setting counted;
    counted.add({}, {click(1)}).limit = 2;
    Player q(counted.plans());
    q.runUntil(3000);
    CHECK(q.take() == "11" && q.runner.finished());
    counted.config.scenarios[0].limit = 3;
    q.runner.update(counted.plans(), q.now);
    q.runUntil(6000);
    CHECK_EQ(q.take(), "111");
    // Plus aucun scénario : fini, et rien ne casse.
    p.runner.update({}, p.now);
    p.runner.strokeDone(p.now);
    CHECK(p.runner.finished() && !p.runner.next(p.now, true));
}

TEST(whatAPlanLeavesOut) {
    Setting s;
    Scenario& scenario = s.add({text("A")}, {click(1), click(2), {StepKind::ClickTarget}});
    s.config.cursors[1].enabled = false;
    auto plans = s.plans();
    CHECK_EQ(plans.size(), 1u);
    CHECK_EQ(plans[0].steps.size(), 2u);  // Le curseur éteint est sauté.
    CHECK(!plans[0].conditions[0].onlyLooks);
    CHECK(makePlan(s.config, kScreen).size() == 1);  // Le 3 seul clique encore de lui-même.
    CHECK_EQ(watchedBy(makePlan(s.config, kScreen), plans).size(), 2u);
    scenario.conditions[0].rule = ScreenRule::IsNot;  // Plus rien sur quoi cliquer.
    plans = s.plans();
    CHECK(plans[0].steps.size() == 1 && plans[0].conditions[0].onlyLooks);
    scenario.enabled = false;
    CHECK(s.plans().empty());
    scenario.enabled = true;
    scenario.steps.clear();
    CHECK(s.plans().empty());
}

// N'importe quels scénarios, avec des touchers, des réponses perdues et des réglages changés en plein jeu.
// Ce qui doit toujours tenir : une chose à la fois, jamais une action sans raison, jamais de tour à vide.
TEST(randomScenariosKeepTheRules) {
    std::int64_t moves = 0;
    for (std::uint32_t seed = 1; seed <= 600; ++seed) {
        const int before = testing::failures();
        std::mt19937 random(seed);
        const auto pick = [&](int lo, int hi) { return std::uniform_int_distribution(lo, hi)(random); };
        const auto shuffled = [&] {
            Setting s;
            s.config.cursors[1].watch = text("OK", pick(0, 1) ? ScreenRule::Is : ScreenRule::IsNot);
            s.config.cursors[1].watch.settle = {pick(0, 300), Unit::Milliseconds};
            s.config.cursors[2].method = ClickMethod::Direct;
            for (int i = pick(1, 4); i > 0; --i) {
                std::vector<ScreenCondition> conditions;
                for (int c = pick(0, 3); c > 0; --c) {
                    conditions.push_back(text("A", pick(0, 1) ? ScreenRule::Is : ScreenRule::IsNot));
                }
                std::vector<Step> steps;
                for (int k = pick(0, 6); k > 0; --k) {
                    Step step;
                    step.kind = static_cast<StepKind>(pick(0, 4));
                    step.cursor = pick(1, 3);
                    step.times = pick(1, 3);
                    step.wait = {pick(0, 2) * pick(0, 400), Unit::Milliseconds};
                    steps.push_back(step);
                }
                Scenario& scenario = s.add(std::move(conditions), std::move(steps));
                scenario.match = pick(0, 1) ? MatchKind::Any : MatchKind::All;
                scenario.eachTime = pick(0, 2) == 0;
                scenario.rest = {pick(0, 2) * 100, Unit::Milliseconds};
                scenario.limit = pick(0, 3);
                scenario.enabled = pick(0, 9) > 0;
            }
            return s.plans();
        };
        ScenarioPlans plans = shuffled();
        ScenarioRunner runner(seed);
        Time now = at(0);
        runner.start(plans, now);
        std::optional<Time> landing;  // Du doigt en cours.
        std::optional<std::pair<int, Time>> asked;
        std::map<int, std::int64_t> budget;
        for (int i = 0; i < 1500; ++i) {
            if (landing && now >= *landing) {
                landing.reset();
                pick(0, 9) == 0 ? runner.strokeCancelled(now + Millis{pick(0, 400)}) : runner.strokeDone(now);
            }
            if (asked && now >= asked->second) {
                if (runner.awaitsDirect(asked->first)) runner.answerDirect(static_cast<DirectResult>(pick(0, 2)), now);
                asked.reset();
            }
            if (pick(0, 3) == 0) {
                std::vector<ScreenSample> samples;
                for (const CursorPlan& c : watchedBy({}, plans)) {
                    if (c.watch.active() && pick(0, 9) > 0) samples.push_back(seen(c.id, pick(0, 1) == 1));
                }
                runner.setSamples(samples, now - Millis{pick(0, 90)});
            }
            if (pick(0, 199) == 0) {
                plans = shuffled();
                runner.update(plans, now);
            }
            const bool fingers = !landing && pick(0, 9) > 0;
            for (int guard = 0;; ++guard) {
                CHECK(guard < 40);  // Sinon il tourne à vide.
                if (guard >= 40) break;
                const auto move = runner.next(now, fingers && !landing);
                if (!move) break;
                ++moves;
                CHECK(runner.playing());
                CHECK(!landing && !(asked && runner.awaitsDirect(asked->first) && move->click == std::nullopt));
                CHECK(std::any_of(plans.begin(), plans.end(),
                                  [&](const ScenarioPlan& p) { return p.id == move->scenario; }));
                if (move->stroke) {
                    CHECK(fingers && move->stroke->press > 0ms);
                    landing = now + move->stroke->press;
                }
                if (move->click) asked = {move->click->cursorId, now + Millis{pick(0, 30) == 0 ? 9000 : pick(1, 60)}};
            }
            const auto due = runner.nextDue();
            CHECK(!due || due->at > now || due->finger);
            CHECK(!runner.finished() || !runner.playing());
            now += Millis{pick(1, 40)};
        }
        if (testing::failures() != before) {
            std::printf("  graine %u\n", seed);
            break;
        }
    }
    std::printf("scenarios au hasard : %lld actions verifiees\n", static_cast<long long>(moves));
    CHECK(moves > 20'000);
}

// Avec le vrai thread : les scénarios et les curseurs ordinaires partagent l'écran sans se gêner.
TEST(engineSharesTheScreen) {
    Setting s;
    s.add({text("A")}, {{StepKind::ClickTarget}, click(1), {StepKind::Notify}, click(2)});
    s.config.scenarios[0].limit = 2;
    s.config.scenarios[0].rest = {60, Unit::Milliseconds};
    std::mutex mutex;
    std::vector<int> clicks;
    std::atomic<int> told{0};
    std::atomic<bool> stopped{false};
    std::atomic<bool> flying{false};
    ClickEngine* target = nullptr;
    std::vector<std::thread> replies;
    ClickEngine engine(
        [&](const Gesture& gesture) {
            CHECK(!flying.exchange(true));  // Jamais deux gestes à la fois : Android annulerait le premier.
            const std::lock_guard lock(mutex);
            for (const Stroke& stroke : gesture.strokes) clicks.push_back(stroke.cursorId);
            replies.emplace_back([&, id = gesture.id, wait = gesture.length()] {
                std::this_thread::sleep_for(wait);
                flying = false;
                target->onGestureFinished(id, true);
            });
            return true;
        },
        [](const DirectClick&) {}, [&] { stopped = true; }, kMaxStrokes,
        [&](StepKind kind, int scenario) { told += kind == StepKind::Notify && scenario == 1 ? 1 : 0; });
    target = &engine;
    ClickPlan own = makePlan(s.config, kScreen);  // Le curseur 3, à son rythme.
    own[0].limit = 8;
    own[0].interval = 50ms;
    engine.start(own, s.plans());
    for (int i = 0; i < 40 && !stopped; ++i) {
        engine.setSamples({seen(conditionId(1, 0), true)}, ClickEngine::Clock::now());
        std::this_thread::sleep_for(50ms);
    }
    CHECK(stopped);  // Tout le monde a fini : le moteur s'arrête de lui-même.
    {
        const std::lock_guard lock(mutex);
        std::string story;
        int alone = 0;
        for (const int id : clicks) {
            if (id == 3) ++alone;
            else story += id > 0 ? static_cast<char>('0' + id) : '+';
        }
        CHECK_EQ(story, "+12+12");
        CHECK_EQ(alone, 8);
    }
    CHECK_EQ(told.load(), 2);
    for (std::thread& reply : replies) reply.join();
}

HELIX_TEST_MAIN()
