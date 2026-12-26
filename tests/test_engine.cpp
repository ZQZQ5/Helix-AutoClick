// Tests du module engine. Le Planner se teste avec un temps simulé ; seuls les derniers tests
// attendent vraiment, avec le thread du ClickEngine.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <set>
#include <thread>
#include <utility>
#include <vector>

#include "engine/click_engine.h"
#include "engine/click_plan.h"
#include "engine/color_watch.h"
#include "engine/planner.h"
#include "engine/swipe_path.h"
#include "support/check.h"

using namespace helix;
using namespace std::chrono_literals;

namespace {

using Time = Planner::Time;

constexpr Millis kOverhead{13};  // Mesuré sur téléphone : ce que coûte un geste, durée en plus.
constexpr std::size_t kOldMaxStrokes = 10;  // Android 7 à 10.
constexpr std::uint32_t kRed = 0xFF0000;
constexpr std::uint32_t kBlue = 0x0000FF;

Time at(std::int64_t ms) { return Time{} + 1h + Millis{ms}; }
std::int64_t msOf(Time t) { return std::chrono::floor<Millis>(t - at(0)).count(); }

// ---- Écriture courte des plans ----

CursorPlan cursor(int id, Millis interval, Millis press = 0ms, std::int64_t limit = 0) {
    CursorPlan c;
    c.id = id;
    c.at = {static_cast<float>(id * 10), static_cast<float>(id * 20)};
    c.interval = interval;
    c.press = press;
    c.limit = limit;
    return c;
}

CursorPlan follower(int id, int leader, Millis delay = 0ms, Millis press = 5ms) {
    CursorPlan c = cursor(id, 100ms, press);
    c.after = leader;
    c.linkDelay = delay;
    return c;
}

CursorPlan preceding(int id, int target, Millis delay = 0ms, Millis press = 5ms) {
    CursorPlan c = follower(id, 0, delay, press);
    c.before = target;
    return c;
}

CursorPlan onColor(CursorPlan c, ScreenRule rule, bool recheck, std::uint32_t rgb = kRed) {
    c.watch = {rule, rgb, 10, recheck};
    c.watch.again = false;  // Le nombre de clics est un total, sauf avec inRounds().
    c.watch.settle = {};    // Sans attente après un clic, sauf avec settling().
    return c;
}

CursorPlan settling(CursorPlan c, std::int64_t ms) {
    c.watch.settle = {ms, Unit::Milliseconds};
    return c;
}

CursorPlan inRounds(CursorPlan c) {
    c.watch.again = true;
    return c;
}

// ---- Un téléphone simulé ----

struct Click {
    int id;
    std::int64_t start;
    std::int64_t end;
};

struct Phone {
    Planner planner;
    Time now = at(0);
    std::int64_t horizon = 0;  // Un geste peut déborder : on ne compte que ce qui part avant.
    std::vector<Click> clicks;
    int gestures = 0;

    explicit Phone(ClickPlan plan) { planner.start(std::move(plan), at(0)); }

    // Exécute tout ce qui est dû avant `end`, comme le ferait ClickEngine.
    void runUntil(std::int64_t end) {
        horizon = end;
        while (const auto due = planner.nextDue()) {
            if (*due >= at(end)) break;
            now = std::max(now, *due);
            const auto strokes = planner.plan(now);
            CHECK(!strokes.empty());
            if (strokes.empty()) return;
            const std::int64_t origin = msOf(now);
            for (const Stroke& s : strokes) {
                clicks.push_back({s.cursorId, origin + s.start.count(), origin + s.end().count()});
            }
            ++gestures;
            now += Gesture{0, strokes}.length() + kOverhead;
        }
        now = std::max(now, at(end));
    }

    std::vector<Click> of(int id) const {
        std::vector<Click> own;
        for (const Click& c : clicks) {
            if (c.id == id && c.start < horizon) own.push_back(c);
        }
        return own;
    }
    std::size_t count(int id) const { return of(id).size(); }
};

std::vector<int> ids(const std::vector<Stroke>& strokes) {
    std::vector<int> result;
    for (const Stroke& s : strokes) result.push_back(s.cursorId);
    return result;
}

// ---- Règles valables pour tout geste ----

bool isShort(Millis press) { return press <= 100ms; }

void checkGesture(const std::vector<Stroke>& strokes, std::size_t maxStrokes = kMaxStrokes) {
    if (strokes.empty()) return;
    CHECK_EQ(strokes.front().start.count(), 0);
    CHECK(strokes.size() <= maxStrokes);
    for (std::size_t i = 0; i < strokes.size(); ++i) {
        const Stroke& s = strokes[i];
        CHECK(s.press >= 1ms);
        CHECK(s.end() <= kMaxGestureLength);
        std::size_t down = 1;
        for (std::size_t j = 0; j < i; ++j) {
            const Stroke& before = strokes[j];
            CHECK(before.start <= s.start);
            const bool touching = before.end() >= s.start;
            if (touching) ++down;
            CHECK(!(touching && before.cursorId == s.cursorId));
            CHECK(!(touching && isShort(before.press) && isShort(s.press)));
        }
        CHECK(down <= kMaxSimultaneousStrokes);
    }
}

}  // namespace

// ==== click_plan ====

// ---- Attentes au hasard ----

TEST(random_interval_stays_within_bounds_and_varies) {
    CursorPlan c = cursor(1, 100ms, 5ms);
    c.intervalUpTo = 300ms;
    Phone phone({c});
    phone.runUntil(400'000);
    const std::vector<Click> clicks = phone.of(1);
    std::int64_t low = 1000;
    std::int64_t high = 0;
    for (std::size_t i = 1; i < clicks.size(); ++i) {
        const std::int64_t gap = clicks[i].start - clicks[i - 1].start;
        low = std::min(low, gap);
        high = std::max(high, gap);
        // Un geste en cours peut retarder un clic d'une quinzaine de ms, jamais l'avancer
        // de plus que ce retard.
        CHECK(gap >= 80 && gap <= 320);
    }
    CHECK(low < 110 && high > 290);
    // 200 ms en moyenne : ni dérive, ni préférence pour un bout de l'intervalle.
    CHECK(clicks.size() > 1900 && clicks.size() < 2100);
}

TEST(random_delay_between_two_cursors) {
    CursorPlan second = follower(2, 1, 50ms);
    second.linkDelayUpTo = 150ms;
    Phone phone({cursor(1, 400ms, 10ms), second});
    phone.runUntil(200'000);
    const std::vector<Click> first = phone.of(1);
    const std::vector<Click> then = phone.of(2);
    CHECK(then.size() + 1 >= first.size());
    std::int64_t low = 1000;
    std::int64_t high = 0;
    for (std::size_t i = 0; i < std::min(first.size(), then.size()); ++i) {
        const std::int64_t delay = then[i].start - first[i].end;
        low = std::min(low, delay);
        high = std::max(high, delay);
        CHECK(delay >= 50 && delay <= 170);
    }
    CHECK(low < 60 && high > 140);
}

TEST(random_bounds_work_in_any_order) {
    Config config;
    config.timing.interval = {300, Unit::Milliseconds};
    config.timing.intervalSpread = {true, {100, Unit::Milliseconds}};
    config.cursors[0].linkDelay = {2'000, Unit::Seconds};
    config.cursors[0].linkSpread = {false, {5'000, Unit::Seconds}};
    const ClickPlan plan = makePlan(config, {100, 100});
    CHECK(plan[0].interval == 100ms && plan[0].intervalUpTo == 300ms);
    CHECK(plan[0].linkDelay == 2s && plan[0].linkDelayUpTo == 2s);  // Hasard coupé : fixe.
}

TEST(changing_something_else_keeps_the_drawn_delay) {
    CursorPlan second = follower(2, 1, 1000ms);
    second.linkDelayUpTo = 5000ms;
    Planner planner;
    planner.start({cursor(1, 1h, 5ms), second}, at(0));
    CHECK_EQ(planner.plan(at(0)).size(), 1u);
    const auto due = planner.nextDue();
    CHECK(due && *due >= at(1005) && *due <= at(5005));
    second.press = 20ms;
    planner.update({cursor(1, 1h, 5ms), second}, at(100));
    CHECK(planner.nextDue() == due);
    second.linkDelayUpTo = 1000ms;  // Nouvelles bornes : nouveau tirage, depuis le même clic.
    planner.update({cursor(1, 1h, 5ms), second}, at(200));
    CHECK(planner.nextDue() == at(1005));
}

TEST(positionsStayOnScreen) {
    Cursor c;
    c.position = {0.5f, 0.25f};
    CHECK_EQ(onScreen(c, {1080, 2400}).x, 540.f);
    CHECK_EQ(onScreen(c, {1080, 2400}).y, 600.f);
    c.position = {1.f, 7.f};
    CHECK_EQ(onScreen(c, {1080, 2400}).x, 1079.f);
    CHECK_EQ(onScreen(c, {1080, 2400}).y, 2399.f);
    c.position = {-1.f, 0.f};
    CHECK_EQ(onScreen(c, {1080, 2400}).x, 0.f);
    CHECK_EQ(onScreen(c, {0, 0}).x, 0.f);
    CHECK_EQ(onScreen(c, {0, 0}).y, 0.f);
}

TEST(planAppliesTheConfig) {
    Config config;
    config.timing = {{200, Unit::Milliseconds}, {30, Unit::Milliseconds}, 7};
    config.cursors = {Cursor{1}, Cursor{2}, Cursor{3}, Cursor{4}};
    config.cursors[1].enabled = false;
    config.cursors[2].ownTiming = true;
    config.cursors[2].timing = {{2000, Unit::Seconds}, {0, Unit::Milliseconds}, 0};
    config.cursors[2].linkedTo = 1;  // Sans effet : il est réglé sur « intervalle ».
    config.cursors[3].trigger = Trigger::After;
    config.cursors[3].linkedTo = 1;
    config.cursors[3].linkDelay = {500, Unit::Milliseconds};
    config.cursors[3].watch = {ScreenRule::IsNot, kBlue, 25, false};

    const ClickPlan plan = makePlan(config, {1000, 2000});
    CHECK_EQ(plan.size(), 3u);
    CHECK_EQ(plan[0].id, 1);
    CHECK_EQ(plan[0].at.x, 500.f);
    CHECK_EQ(plan[0].interval.count(), 200);
    CHECK_EQ(plan[0].press.count(), 30);
    CHECK_EQ(plan[0].limit, 7);
    CHECK_EQ(plan[0].after, 0);
    CHECK_EQ(plan[1].id, 3);
    CHECK_EQ(plan[1].interval.count(), 2000);
    CHECK_EQ(plan[1].press.count(), 0);
    CHECK_EQ(plan[1].limit, 0);
    CHECK_EQ(plan[1].after, 0);
    CHECK_EQ(plan[2].id, 4);
    CHECK_EQ(plan[2].after, 1);
    CHECK_EQ(plan[2].linkDelay.count(), 500);
    CHECK(plan[2].watch == config.cursors[3].watch);
}

// ==== color_watch ====

namespace {

// Une capture dont les lignes sont plus longues que l'image, comme sur un vrai téléphone.
struct Capture {
    int width;
    int height;
    std::size_t stride;
    std::vector<std::uint8_t> bytes;

    Capture(int w, int h, std::uint32_t rgb)
        : width(w), height(h), stride(static_cast<std::size_t>(w) * 4 + 12),
          bytes(stride * static_cast<std::size_t>(h), 0xAA) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) set(x, y, rgb);
        }
    }
    void set(int x, int y, std::uint32_t rgb) {
        std::uint8_t* p =
            &bytes[static_cast<std::size_t>(y) * stride + static_cast<std::size_t>(x) * 4];
        p[0] = static_cast<std::uint8_t>(rgb >> 16);
        p[1] = static_cast<std::uint8_t>(rgb >> 8);
        p[2] = static_cast<std::uint8_t>(rgb);
        p[3] = 0xFF;
    }
    ScreenImage image() const { return {bytes.data(), width, height, stride}; }
};

}  // namespace

TEST(toleranceIsPerChannel) {
    CHECK(matches(0x102030, 0x102030, 0));
    CHECK(!matches(0x102030, 0x102031, 0));
    CHECK(matches(0x000000, 0x191919, 10));   // 25 sur 25,5 permis.
    CHECK(!matches(0x000000, 0x00001A, 10));  // 26 sur une seule composante suffit.
    CHECK(!matches(0x1A0000, 0x000000, 10));
    CHECK(matches(0x000000, 0xFFFFFF, 100));
}

TEST(colorIsAveragedInsideTheImage) {
    Capture capture(20, 10, 0x123456);
    CHECK_EQ(colorAt(capture.image(), {10, 5}), 0x123456u);
    // Un pixel parasite de 90 sur neuf ne pèse que 10.
    Capture noisy(20, 10, 0);
    noisy.set(11, 6, 0x5A0000);
    CHECK_EQ(colorAt(noisy.image(), {10.9f, 5.2f}), 0x0A0000u);
    CHECK_EQ(colorAt(noisy.image(), {9, 5}), 0u);
    // Aux bords, seuls les pixels de l'image comptent : jamais ceux de remplissage (0xAA).
    for (const Point p : {Point{0, 0}, Point{19, 0}, Point{0, 9}, Point{19, 9}, Point{-50, 400},
                          Point{1e9f, -1e9f}}) {
        CHECK_EQ(colorAt(capture.image(), p), 0x123456u);
    }
    Capture single(1, 1, kBlue);
    CHECK_EQ(colorAt(single.image(), {0, 0}), kBlue);
    CHECK_EQ(colorAt({}, {0, 0}), 0u);
}

TEST(onlyColorCursorsAreRead) {
    Capture capture(200, 200, kBlue);
    capture.set(20, 40, 0xFFFFFF);
    ColorWatch watch;
    CHECK(watch.sample(capture.image()).empty());
    watch.setPlan({cursor(1, 100ms), onColor(cursor(2, 100ms), ScreenRule::Is, true),
                   onColor(cursor(3, 100ms), ScreenRule::IsNot, false)},
                  {200, 200});
    const auto samples = watch.sample(capture.image());
    CHECK_EQ(samples.size(), 2u);
    CHECK_EQ(samples[0].cursorId, 2);
    CHECK_EQ(samples[0].rgb, 0x1C1CFFu);  // Un pixel blanc sur neuf.
    CHECK_EQ(samples[1].cursorId, 3);
    CHECK_EQ(samples[1].rgb, kBlue);
    CHECK(watch.sample({}).empty());
    watch.setPlan({cursor(1, 100ms)}, {200, 200});
    CHECK(watch.sample(capture.image()).empty());
}

TEST(aCaptureFromBeforeARotationIsIgnored) {
    const ClickPlan plan{onColor(cursor(1, 100ms), ScreenRule::Is, true)};
    const Capture portrait(100, 200, kRed);
    const Capture landscape(200, 100, kRed);
    ColorWatch watch;
    watch.setPlan(plan, {100, 200});
    CHECK_EQ(watch.sample(portrait.image()).size(), 1u);
    CHECK(watch.sample(landscape.image()).empty());
    watch.setPlan(plan, {200, 100});
    CHECK(watch.sample(portrait.image()).empty());
    CHECK_EQ(watch.sample(landscape.image()).size(), 1u);
    CHECK(watch.sample(Capture(200, 101, kRed).image()).empty());
    CHECK(watch.sample(Capture(201, 100, kRed).image()).empty());
}

// ==== Planner : cadence ====

TEST(swipesGoFromStartToEnd) {
    Config config;
    Cursor& swipe = config.cursors.front();
    swipe.position = {0.5f, 0.75f};
    swipe.setMotion(Motion::Swipe);
    swipe.swipeBy = {0.25f, -0.5f};
    swipe.swipeTime = {300, Unit::Milliseconds};
    swipe.method = ClickMethod::Direct;  // Gardé en mémoire, mais un bouton ne sait pas glisser.
    config.addCursor({0.25f, 0.25f});
    const ClickPlan plan = makePlan(config, {1000, 2000});
    CHECK(plan[0].method == ClickMethod::Finger);
    CHECK(!plan[1].swipe);

    Planner p;
    p.start(plan, at(0));
    CHECK(p.planDirect(at(0)).empty());
    int swipes = 0;
    for (const Stroke& stroke : p.plan(at(0))) {
        CHECK_EQ(stroke.swipe.has_value(), stroke.cursorId == 1);
        if (!stroke.swipe) continue;
        ++swipes;
        CHECK(stroke.at == (Point{500, 1500}));
        CHECK(stroke.swipe->to == (Point{750, 500}));
        CHECK_EQ(stroke.press.count(), 300);
    }
    CHECK(swipes >= 1);

    config.cursors.front().swipeTime = {0, Unit::Milliseconds};
    CHECK_EQ(makePlan(config, {1000, 2000})[0].press.count(), kMinSwipeMs);
}

TEST(swipeTimesAddUpWithinTheLimit) {
    Config config;
    Cursor& swipe = config.cursors.front();
    swipe.setMotion(Motion::Swipe);
    swipe.swipeTime = {300, Unit::Milliseconds};
    swipe.holdStart = {500, Unit::Milliseconds};
    swipe.holdEnd = {200, Unit::Milliseconds};
    CursorPlan plan = makePlan(config, {1000, 2000}).front();
    CHECK_EQ(plan.press.count(), 1'000);
    CHECK_EQ(plan.swipe->holdStart.count(), 500);
    CHECK_EQ(plan.swipe->holdEnd.count(), 200);

    swipe.holdStart = {59'000, Unit::Seconds};
    swipe.holdEnd = {59'000, Unit::Seconds};
    plan = makePlan(config, {1000, 2000}).front();
    CHECK_EQ(plan.press.count(), kMaxPressMs);
    CHECK_EQ(plan.swipe->holdStart.count(), 59'000);
    CHECK_EQ(plan.swipe->holdEnd.count(), 700);
}

// Où est le doigt à l'instant `ms`, comme Android le calcule : à vitesse constante sur le tracé.
Point fingerAt(const std::vector<Point>& path, float press, float ms) {
    double total = 0;
    for (std::size_t i = 1; i < path.size(); ++i) total += length(path[i] - path[i - 1]);
    double left = total * ms / press;
    for (std::size_t i = 1; i < path.size(); ++i) {
        const float step = length(path[i] - path[i - 1]);
        if (left <= step && step > 0) {
            return path[i - 1] + (path[i] - path[i - 1]) * static_cast<float>(left / step);
        }
        left -= step;
    }
    return path.back();
}

TEST(theFingerWaitsAtBothEnds) {
    struct Case {
        Point to;
        int hold, moving, after;
    };
    for (const Case& c : {Case{{100, 1100}, 500, 300, 200}, Case{{900, 100}, 0, 300, 400},
                          Case{{103, 104}, 600, 50, 0}, Case{{1000, 2300}, 5'000, 40, 5'000},
                          Case{{100, 900}, 0, 300, 0}}) {
        const Point from{100, 100};
        const Stroke stroke{1, from, 0ms, Millis{c.hold + c.moving + c.after},
                            Swipe{c.to, Millis{c.hold}, Millis{c.after}}};
        const std::vector<Point> path = strokePath(stroke);
        CHECK(path.front() == from);
        CHECK(path.back() == c.to);
        CHECK(path.size() < 400'000);
        const auto at = [&](int ms) {
            return fingerAt(path, static_cast<float>(stroke.press.count()), static_cast<float>(ms));
        };
        // Les applis tolèrent au moins 8 pixels avant d'y voir un mouvement.
        for (int ms = 0; ms <= c.hold; ms += 7) CHECK(length(at(ms) - from) < 5);
        const Point middle = from + (c.to - from) * 0.5f;
        const float speed = length(c.to - from) / static_cast<float>(c.moving);
        CHECK(length(at(c.hold + c.moving / 2) - middle) < 2 * speed + 1);
        for (int ms = 0; ms <= c.after; ms += 7) {
            CHECK(length(at(c.hold + c.moving + ms) - c.to) < 5 + 2 * speed);
        }
        for (const Point p : path) CHECK(distanceToSegment(p, from, c.to) < 0.01f);  // Sur l'écran.
    }
    CHECK_EQ(strokePath({1, {5, 5}, 0ms, 40ms, {}}).size(), 1u);
    CHECK_EQ(strokePath({1, {5, 5}, 0ms, 40ms, Swipe{{5, 5}, 0ms, 0ms}}).size(), 1u);
    CHECK_EQ(strokePath({1, {5, 5}, 0ms, 40ms, Swipe{{9, 5}, 0ms, 0ms}}).size(), 2u);
}

TEST(pressDefaultsFollowTheInterval) {
    const auto pressFor = [](Millis interval, Millis press) {
        Planner p;
        p.start({cursor(1, interval, press)}, at(0));
        return p.plan(at(0)).front().press.count();
    };
    CHECK_EQ(pressFor(0ms, 0ms), 1);
    CHECK_EQ(pressFor(1ms, 0ms), 1);
    CHECK_EQ(pressFor(20ms, 0ms), 10);
    CHECK_EQ(pressFor(80ms, 0ms), 40);
    CHECK_EQ(pressFor(1h, 0ms), 40);
    CHECK_EQ(pressFor(20ms, 300ms), 300);
    CHECK_EQ(pressFor(20ms, 10min), 60'000);
}

TEST(aThousandClicksDoNotDrift) {
    for (const Millis interval : {100ms, 37ms, 1000ms}) {
        Phone phone({cursor(1, interval)});
        phone.runUntil(1000 * interval.count());
        const auto clicks = phone.of(1);
        CHECK_EQ(clicks.size(), 1000u);
        CHECK_EQ(clicks.back().start, 999 * interval.count());
    }
    // Plus vite que ce que les gestes permettent un par un : la moyenne tient quand même.
    for (const Millis interval : {10ms, 13ms, 16ms}) {
        Phone fast({cursor(1, interval)});
        fast.runUntil(1000 * interval.count());
        CHECK(fast.count(1) >= 998 && fast.count(1) <= 1000);
    }
}

TEST(aLateReplyDoesNotShiftTheCadence) {
    Planner p;
    p.start({cursor(1, 100ms)}, at(0));
    p.plan(at(0));
    CHECK_EQ(p.plan(at(130)).size(), 1u);  // 30 ms de retard…
    CHECK_EQ(msOf(*p.nextDue()), 200);     // … oubliés au clic d'après.
}

TEST(missedClicksAreNotCaughtUp) {
    Planner p;
    p.start({cursor(1, 50ms)}, at(0));
    p.plan(at(0));
    const auto late = p.plan(at(5000));
    CHECK_EQ(late.size(), 2u);  // Pas 100 : le clic en retard, puis le suivant à sa cadence.
    CHECK_EQ(late[1].start.count(), 50);
    CHECK_EQ(msOf(*p.nextDue()), 5100);
}

TEST(aPressLongerThanTheIntervalWins) {
    Phone phone({cursor(1, 10ms, 30ms)});
    phone.runUntil(2000);
    const auto clicks = phone.of(1);
    for (std::size_t i = 1; i < clicks.size(); ++i) CHECK(clicks[i].start > clicks[i - 1].end);
    CHECK(clicks.size() > 45);
}

TEST(nothingLeavesEarly) {
    Planner p;
    p.start({cursor(1, 100ms)}, at(500));
    CHECK(p.plan(at(499)).empty());
    CHECK_EQ(msOf(*p.nextDue()), 500);
    CHECK_EQ(p.plan(at(500)).size(), 1u);
    CHECK(p.plan(at(599)).empty());
    CHECK_EQ(msOf(*p.nextDue()), 600);
}

TEST(hugeIntervalsDoNotOverflow) {
    Planner p;
    p.start({cursor(1, Millis{kMaxDurationMs}), follower(2, 1, Millis{kMaxDurationMs})}, at(0));
    CHECK_EQ(ids(p.plan(at(0))).size(), 1u);
    CHECK_EQ(msOf(*p.nextDue()), kMaxDurationMs);
    p.update({cursor(1, Millis{kMaxDurationMs}), follower(2, 1, 0ms)}, at(1000));
    CHECK_EQ(msOf(*p.nextDue()), 40);
}

// ==== Planner : plusieurs curseurs ====

TEST(twoCursorsKeepTheirOwnPace) {
    Phone phone({cursor(1, 100ms, 10ms), cursor(2, 250ms, 10ms)});
    phone.runUntil(10'000);
    CHECK_EQ(phone.count(1), 100u);
    CHECK_EQ(phone.count(2), 40u);
    // Chaque clic part à l'heure, au pire après l'appui de l'autre et la fin d'un geste.
    const auto slow = phone.of(2);
    for (std::size_t i = 0; i < slow.size(); ++i) {
        const auto wait = slow[i].start - static_cast<std::int64_t>(i) * 250;
        CHECK(wait >= 0 && wait <= 11 + kOverhead.count());
    }
}

TEST(fiveCursorsShareOneGesture) {
    ClickPlan plan;
    for (int id = 1; id <= 5; ++id) plan.push_back(cursor(id, 1000ms, 10ms));
    Planner p;
    p.start(plan, at(0));
    const auto strokes = p.plan(at(0));
    CHECK(ids(strokes) == (std::vector<int>{1, 2, 3, 4, 5}));
    for (std::size_t i = 0; i < strokes.size(); ++i) {
        CHECK_EQ(strokes[i].start.count(), static_cast<std::int64_t>(i) * 11);
        CHECK_EQ(strokes[i].at.x, static_cast<float>(strokes[i].cursorId * 10));
    }
    Phone phone(plan);
    phone.runUntil(60'000);
    for (int id = 1; id <= 5; ++id) CHECK_EQ(phone.count(id), 60u);
}

TEST(theEarliestDueGoesFirst) {
    Planner p;
    p.start({cursor(1, 100ms, 10ms), cursor(2, 70ms, 10ms)}, at(0));
    p.plan(at(0));
    // En retard tous les deux : 2 était dû à 70, 1 à 100.
    CHECK(ids(p.plan(at(120))) == (std::vector<int>{2, 1, 2}));
}

TEST(whatIsDueWithinTheWindowIsGrouped) {
    Planner p;
    p.start({cursor(1, 1000ms, 5ms), cursor(2, 1000ms, 5ms)}, at(0));
    p.update({cursor(1, 1000ms, 5ms)}, at(0));
    p.plan(at(0));
    p.update({cursor(1, 1000ms, 5ms), cursor(2, 1000ms, 5ms)}, at(941));
    p.plan(at(941));  // 1 est dû à 1000 : 59 ms plus tard, donc dans le même geste.
    CHECK_EQ(msOf(*p.nextDue()), 1941);
    Planner q;
    q.start({cursor(1, 60ms, 5ms)}, at(0));
    CHECK_EQ(q.plan(at(0)).size(), 1u);  // Dû à 60 tout juste : au geste suivant.
}

TEST(flatOutIsShared) {
    for (const int cursors : {1, 2, 3, 5}) {
        ClickPlan plan;
        for (int id = 1; id <= cursors; ++id) plan.push_back(cursor(id, 0ms));
        Phone phone(plan);
        phone.runUntil(5000);
        std::size_t least = phone.clicks.size();
        std::size_t most = 0;
        for (int id = 1; id <= cursors; ++id) {
            least = std::min(least, phone.count(id));
            most = std::max(most, phone.count(id));
        }
        CHECK(most - least <= 1);
        CHECK_EQ(phone.clicks.size(), static_cast<std::size_t>(phone.gestures) * kMaxStrokes);
        // Ils alternent : jamais deux clics de suite du même.
        for (std::size_t i = 1; cursors > 1 && i < phone.clicks.size(); ++i) {
            CHECK(phone.clicks[i].id != phone.clicks[i - 1].id);
        }
        CHECK(phone.clicks.size() > 1800);
    }
}

TEST(flatOutDoesNotStarveASlowCursor) {
    Phone phone({cursor(1, 0ms), cursor(2, 200ms)});
    phone.runUntil(10'000);
    CHECK_EQ(phone.count(2), 50u);
    CHECK(phone.count(1) > 2000);
}

TEST(aLongPressDoesNotBlockTheOthers) {
    Planner p;
    p.start({cursor(1, 10s, 5s), cursor(2, 500ms, 10ms)}, at(0));
    const auto strokes = p.plan(at(0));
    checkGesture(strokes);
    CHECK_EQ(strokes.size(), 11u);  // L'appui long, et les dix clics de l'autre pendant ce temps.
    CHECK_EQ(strokes[0].cursorId, 1);
    CHECK_EQ(strokes[0].press.count(), 5000);
    for (std::size_t i = 1; i < strokes.size(); ++i) {
        CHECK_EQ(strokes[i].cursorId, 2);
        CHECK_EQ(strokes[i].start.count(), static_cast<std::int64_t>(i - 1) * 500);
    }
    CHECK_EQ(msOf(*p.nextDue()), 5000);
}

TEST(longPressesOverlapButNotTheirOwn) {
    Planner p;
    p.start({cursor(1, 0ms, 300ms), cursor(2, 0ms, 200ms), cursor(3, 1000ms, 101ms),
             cursor(4, 1000ms, 100ms), cursor(5, 1000ms, 100ms)},
            at(0));
    const auto strokes = p.plan(at(0));
    checkGesture(strokes);
    CHECK((std::vector<int>{1, 2, 3, 4}) ==
          ids({strokes.begin(), strokes.begin() + 4}));  // Tous posés en même temps.
    CHECK_EQ(strokes[3].start.count(), 0);
    CHECK_EQ(strokes[4].cursorId, 5);
    CHECK_EQ(strokes[4].start.count(), 101);
}

TEST(androidLimitsHold) {
    ClickPlan holds;
    for (int id = 1; id <= 12; ++id) holds.push_back(cursor(id, 1h, 5s));
    Planner p;
    p.start(holds, at(0));
    auto strokes = p.plan(at(0));
    checkGesture(strokes);
    CHECK_EQ(strokes.size(), 12u);
    CHECK_EQ(strokes[9].start.count(), 0);
    CHECK_EQ(strokes[10].start.count(), 5001);  // Le onzième doigt attend qu'un autre se lève.

    ClickPlan taps;
    for (int id = 1; id <= 30; ++id) taps.push_back(cursor(id, 1h));
    p.start(taps, at(0));
    CHECK_EQ(p.plan(at(0)).size(), 20u);
    strokes = p.plan(at(900));
    CHECK_EQ(strokes.size(), 10u);
    CHECK_EQ(strokes.front().cursorId, 21);

    p.start({cursor(1, 1h, 60s), cursor(2, 1h, 60s), follower(3, 1, 0ms, 60s)}, at(0));
    CHECK_EQ(p.plan(at(0)).size(), 2u);  // Le troisième dépasserait la minute : geste suivant.
    CHECK_EQ(msOf(*p.nextDue()), 60'001 - 1);
    CHECK(ids(p.plan(at(60'013))) == (std::vector<int>{3}));
}

TEST(olderAndroidsGetShorterGestures) {
    ClickPlan taps;
    for (int id = 1; id <= 12; ++id) taps.push_back(cursor(id, 1h, 5ms));
    Planner p(kOldMaxStrokes);
    p.start(taps, at(0));
    const auto strokes = p.plan(at(0));
    checkGesture(strokes, kOldMaxStrokes);
    CHECK_EQ(strokes.size(), kOldMaxStrokes);
    CHECK(ids(p.plan(at(100))) == (std::vector<int>{11, 12}));  // Le reste suit, rien ne se perd.
    CHECK_EQ(msOf(*p.nextDue()), 3'600'000);
}

// ==== Planner : curseurs suiveurs ====

TEST(aFollowerClicksAfterEachClick) {
    Phone phone({cursor(1, 100ms, 10ms), follower(2, 1)});
    phone.runUntil(10'000);
    const auto lead = phone.of(1);
    const auto next = phone.of(2);
    CHECK_EQ(lead.size(), 100u);
    CHECK_EQ(next.size(), 100u);
    for (std::size_t i = 0; i < next.size(); ++i) CHECK_EQ(next[i].start, lead[i].end + 1);
}

TEST(aChainRunsInOneGesture) {
    Planner p;
    p.start({follower(3, 2), follower(2, 1), cursor(1, 1000ms, 10ms)}, at(0));
    const auto strokes = p.plan(at(0));
    CHECK(ids(strokes) == (std::vector<int>{1, 2, 3}));
    CHECK_EQ(strokes[1].start.count(), 11);
    CHECK_EQ(strokes[2].start.count(), 17);
    CHECK_EQ(msOf(*p.nextDue()), 1000);
}

TEST(aFollowerWaitsForItsDelay) {
    Phone phone({cursor(1, 1000ms, 10ms), follower(2, 1, 300ms), follower(3, 2, 20ms)});
    phone.runUntil(10'000);
    const auto lead = phone.of(1);
    const auto second = phone.of(2);
    const auto third = phone.of(3);
    CHECK_EQ(second.size(), 10u);
    CHECK_EQ(third.size(), 10u);
    for (std::size_t i = 0; i < 10; ++i) {
        CHECK_EQ(second[i].start, lead[i].end + 300);
        CHECK_EQ(third[i].start, second[i].end + 20);
    }
}

TEST(aSlowFollowerDoesNotPileUp) {
    Phone phone({cursor(1, 100ms, 10ms), follower(2, 1, 450ms)});
    phone.runUntil(10'000);
    const auto next = phone.of(2);
    CHECK_EQ(phone.count(1), 100u);
    // Cinq clics du premier par clic du second, mais jamais zéro.
    CHECK(next.size() >= 19 && next.size() <= 20);
    for (std::size_t i = 1; i < next.size(); ++i) CHECK(next[i].start - next[i - 1].end >= 450);
}

TEST(aRaisedLimitWaitsForTheNextTurn) {
    CursorPlan second = follower(2, 1);
    second.limit = 1;
    Planner p;
    p.start({cursor(1, 1000ms, 10ms), second}, at(0));
    CHECK(ids(p.plan(at(0))) == (std::vector<int>{1, 2}));
    CHECK(ids(p.plan(at(1000))) == (std::vector<int>{1}));
    second.limit = 2;
    p.update({cursor(1, 1000ms, 10ms), second}, at(1500));
    CHECK_EQ(msOf(*p.nextDue()), 2000);  // Pas un clic en retard, né quand il avait fini.
    CHECK(ids(p.plan(at(2000))) == (std::vector<int>{1, 2}));
}

TEST(aCursorClicksBeforeAnother) {
    Phone phone({cursor(1, 100ms, 5ms), preceding(2, 1)});
    phone.runUntil(1000);
    const auto first = phone.of(2);
    const auto then = phone.of(1);
    CHECK_EQ(then.size(), 10u);  // Le rythme du curseur 1 ne change pas.
    CHECK_EQ(first.size(), 10u);
    for (std::size_t i = 0; i < then.size(); ++i) {
        CHECK(first[i].end < then[i].start && then[i].start - first[i].start < 30);
        CHECK(first[i].start >= static_cast<std::int64_t>(i) * 100);
    }
}

TEST(theDelayBeforeAnother) {
    Phone phone({cursor(1, 500ms, 5ms), preceding(2, 1, 200ms)});
    phone.runUntil(3000);
    const auto first = phone.of(2);
    const auto then = phone.of(1);
    CHECK_EQ(then.size(), 6u);
    for (std::size_t i = 0; i < then.size(); ++i) {
        CHECK(then[i].start >= first[i].end + 200 && then[i].start < first[i].end + 230);
    }
    // Plus long que l'intervalle : il commande, sans clic en retard qui s'accumule.
    Phone slow({cursor(1, 50ms, 5ms), preceding(2, 1, 200ms)});
    slow.runUntil(2100);
    CHECK(slow.count(1) >= 8 && slow.count(1) <= 11);
    CHECK(slow.count(2) - slow.count(1) <= 1);
}

TEST(severalBeforeTheSame) {
    // 3 avant 2 avant 1, et 4 avant 1 aussi.
    Phone phone({cursor(1, 200ms, 5ms), preceding(2, 1), preceding(3, 2), preceding(4, 1)});
    phone.runUntil(1000);
    CHECK_EQ(phone.count(1), 5u);
    for (std::size_t i = 0; i < 5; ++i) {
        CHECK(phone.of(3)[i].end < phone.of(2)[i].start);
        CHECK(phone.of(2)[i].end < phone.of(1)[i].start);
        CHECK(phone.of(4)[i].end < phone.of(1)[i].start);
    }
    Phone slow({cursor(1, 900ms, 5ms), preceding(2, 1, 100ms), preceding(3, 2, 200ms)});
    slow.runUntil(2700);
    CHECK_EQ(slow.count(1), 3u);
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(slow.of(3)[i].end + 200 <= slow.of(2)[i].start && slow.of(2)[i].end + 100 <= slow.of(1)[i].start);
    }
    // Un suiveur réveille aussi celui qui passe avant lui : 1, puis 3, puis 2.
    Phone chain({cursor(1, 200ms, 5ms), follower(2, 1), preceding(3, 2)});
    chain.runUntil(1000);
    CHECK_EQ(chain.count(2), 5u);
    CHECK(chain.of(1)[0].end < chain.of(3)[0].start && chain.of(3)[0].end < chain.of(2)[0].start);
}

TEST(whatStopsOneDoesNotStopTheOther) {
    // Sa couleur n'est pas là : l'autre clique sans lui.
    Planner p;
    p.start({cursor(1, 100ms, 5ms), onColor(preceding(2, 1), ScreenRule::Is, false)}, at(0));
    CHECK(ids(p.plan(at(0))) == (std::vector<int>{1}));
    p.setSamples({{2, kRed}}, at(50));
    CHECK(ids(p.plan(at(100))) == (std::vector<int>{2, 1}));
    // Celle de l'autre n'est pas là : rien ne part, pas même celui d'avant.
    p.start({onColor(cursor(1, 100ms, 5ms), ScreenRule::Is, false), preceding(2, 1)}, at(0));
    CHECK(p.plan(at(0)).empty() && !p.nextDue());
    p.setSamples({{1, kRed}}, at(50));
    // Le clic suivant, dû à 100, tient déjà dans le même geste.
    CHECK(ids(p.plan(at(50))) == (std::vector<int>{2, 1, 2, 1}));
    // Son nombre de clics est atteint : pareil, l'autre continue.
    Phone phone({cursor(1, 100ms, 5ms), [] {
                     CursorPlan c = preceding(2, 1);
                     c.limit = 3;
                     return c;
                 }()});
    phone.runUntil(1000);
    CHECK(phone.count(2) == 3 && phone.count(1) == 10);
    // Et l'inverse : il s'arrête avec lui.
    Phone both({cursor(1, 100ms, 5ms, 4), preceding(2, 1)});
    both.runUntil(2000);
    CHECK(both.count(1) == 4 && both.count(2) == 4 && both.planner.finished());
    // Seul, il ne clique jamais.
    Phone alone({cursor(3, 100ms, 5ms), preceding(2, 1)});
    alone.runUntil(1000);
    CHECK_EQ(alone.count(2), 0u);
}

TEST(aTouchBetweenTheTwo) {
    Planner p;
    p.start({cursor(1, 100ms, 20ms), preceding(2, 1, 30ms, 20ms)}, at(0));
    const auto strokes = p.plan(at(0));
    CHECK(ids(strokes) == (std::vector<int>{2, 1}));
    // Coupé après le premier clic : il n'est pas refait, l'autre si.
    p.rollback(at(35), at(500));
    CHECK(ids(p.plan(at(500))) == (std::vector<int>{1}));
    CHECK(ids(p.plan(at(600))) == (std::vector<int>{2, 1}));
    // Coupé pendant le premier : les deux sont à refaire.
    p.rollback(at(610), at(1000));
    CHECK(ids(p.plan(at(1000))) == (std::vector<int>{2, 1}));
}

TEST(aFollowerWithoutLeaderNeverClicks) {
    Planner p;
    p.start({follower(2, 9), follower(3, 3), follower(4, 5), follower(5, 4)}, at(0));
    CHECK(!p.nextDue());
    CHECK(p.plan(at(0)).empty());
    CHECK(p.finished());
}

// ==== Planner : couleur ====

TEST(recheckAllowsOneClickPerCapture) {
    Planner p;
    p.start({onColor(cursor(1, 50ms, 10ms), ScreenRule::Is, true)}, at(0));
    CHECK(!p.nextDue());
    CHECK(p.plan(at(0)).empty());
    CHECK(!p.finished());

    p.setSamples({{1, kRed}}, at(100));
    CHECK_EQ(msOf(*p.nextDue()), 0);  // L'échéance était restée en attente.
    CHECK_EQ(p.plan(at(140)).size(), 1u);
    CHECK(!p.nextDue());
    CHECK(p.plan(at(300)).empty());

    p.setSamples({{1, kRed}}, at(145));  // Demandée pendant l'appui : ne prouve rien.
    CHECK(!p.nextDue());
    p.setSamples({{1, kRed}}, at(500));
    CHECK_EQ(p.plan(at(540)).size(), 1u);
    p.setSamples({{1, kBlue}}, at(900));  // La couleur a changé.
    CHECK(!p.nextDue());
    CHECK(p.plan(at(940)).empty());
}

TEST(withoutRecheckARecentCaptureIsEnough) {
    Planner p;
    p.start({onColor(cursor(1, 20ms, 5ms), ScreenRule::Is, false)}, at(0));
    p.setSamples({{1, kRed}}, at(0));
    CHECK_EQ(p.plan(at(40)).size(), 3u);
    CHECK_EQ(p.plan(at(500)).size(), 3u);
    CHECK_EQ(p.plan(at(1470)).size(), 2u);  // À 1510, le relevé aura plus d'une seconde et demie.
    CHECK(!p.nextDue());
    CHECK(p.plan(at(1510)).empty());
    p.setSamples({{1, kRed}}, at(1600));
    CHECK_EQ(p.plan(at(1650)).size(), 3u);
}

TEST(anExpiredCaptureDoesNotSpin) {
    for (const bool recheck : {false, true}) {
        Planner p;
        p.start({onColor(cursor(1, 100ms), ScreenRule::Is, recheck)}, at(0));
        p.setSamples({{1, kRed}}, at(0));
        CHECK(p.nextDue().has_value());
        CHECK(p.plan(at(3000)).empty());  // Le moteur était occupé trop longtemps.
        CHECK(!p.nextDue());
        p.setSamples({{1, kRed}}, at(3100));
        CHECK_EQ(msOf(*p.nextDue()), 0);
        CHECK(!p.plan(at(3150)).empty());
    }
}

TEST(isNotClicksOnAnyOtherColor) {
    Planner p;
    p.start({onColor(cursor(1, 100ms), ScreenRule::IsNot, true)}, at(0));
    CHECK(!p.nextDue());  // Sans relevé, on ne sait pas : pas de clic.
    p.setSamples({{1, 0xF01010}}, at(10));
    CHECK(!p.nextDue());
    p.setSamples({{1, kBlue}}, at(20));
    CHECK_EQ(p.plan(at(30)).size(), 1u);
}

TEST(aBlockedCursorDoesNotBlockTheOthers) {
    Phone phone({onColor(cursor(1, 100ms), ScreenRule::Is, true), cursor(2, 100ms), follower(3, 1)});
    phone.runUntil(5000);
    CHECK_EQ(phone.count(1), 0u);
    CHECK_EQ(phone.count(2), 50u);
    CHECK_EQ(phone.count(3), 0u);
    phone.planner.setSamples({{1, kRed}}, at(5000));
    phone.runUntil(5100);
    CHECK_EQ(phone.count(1), 1u);
    CHECK_EQ(phone.count(3), 1u);
}

TEST(anOldCaptureNeverReplacesANewOne) {
    Planner p;
    p.start({onColor(cursor(1, 100ms), ScreenRule::Is, true)}, at(0));
    p.setSamples({{1, kBlue}}, at(200));
    p.setSamples({{1, kRed}}, at(100));
    CHECK(!p.nextDue());
}

TEST(aColorStillThereStartsTheCountAgain) {
    for (const bool recheck : {false, true}) {
        Planner p;
        p.start({inRounds(onColor(cursor(1, 20ms, 5ms, 1), ScreenRule::Is, recheck))}, at(0));
        p.setSamples({{1, kRed}}, at(0));
        CHECK_EQ(p.plan(at(0)).size(), 1u);
        CHECK(!p.finished());
        CHECK(!p.nextDue());  // Même un relevé tout récent ne suffit pas : il date d'avant le clic.
        CHECK(p.plan(at(200)).empty());
        p.setSamples({{1, kRed}}, at(3));  // Pendant l'appui.
        CHECK(!p.nextDue());
        for (int round = 1; round <= 5; ++round) {
            p.setSamples({{1, kRed}}, at(round * 400));
            CHECK_EQ(p.plan(at(round * 400 + 40)).size(), 1u);
            CHECK(!p.nextDue());
        }
        p.setSamples({{1, kBlue}}, at(2400));
        CHECK(p.plan(at(2440)).empty());
        CHECK(!p.finished());  // Elle peut revenir.
        p.setSamples({{1, kRed}}, at(9000));
        CHECK_EQ(p.plan(at(9040)).size(), 1u);
    }
}

// Un bouton qui met du temps à disparaître ne doit pas être cliqué deux fois.
TEST(theAppGetsTimeToReactToAClick) {
    for (const bool rounds : {false, true}) {
        CursorPlan c = settling(onColor(cursor(1, 15ms, 10ms, rounds ? 1 : 0), ScreenRule::Is, true), 500);
        if (rounds) c = inRounds(c);
        Planner p;
        p.start({c}, at(0));
        p.setSamples({{1, kRed}}, at(0));
        CHECK_EQ(p.plan(at(20)).size(), 1u);  // Le premier part sans attendre.
        for (const int ms : {60, 340, 500, 530}) {  // Toujours visible, mais trop tôt pour y croire.
            p.setSamples({{1, kRed}}, at(ms));
            CHECK(!p.nextDue());
            CHECK(p.plan(at(ms + 40)).empty());
        }
        p.setSamples({{1, kRed}}, at(531));  // Vraiment resté : on reclique.
        CHECK_EQ(p.plan(at(570)).size(), 1u);
        p.setSamples({{1, kBlue}}, at(700));
        p.setSamples({{1, kRed}}, at(1200));  // Disparu puis revenu.
        CHECK_EQ(p.plan(at(1240)).size(), 1u);
    }
    // Sans revérification, une série garde sa cadence ; seule la suivante attend.
    Planner p;
    p.start({settling(inRounds(onColor(cursor(1, 20ms, 5ms, 3), ScreenRule::Is, false)), 500)}, at(0));
    p.setSamples({{1, kRed}}, at(0));
    CHECK_EQ(p.plan(at(0)).size(), 3u);
    p.setSamples({{1, kRed}}, at(400));
    CHECK(p.plan(at(440)).empty());
    p.setSamples({{1, kRed}}, at(600));
    CHECK_EQ(p.plan(at(640)).size(), 3u);
}

TEST(aRoundIsWholeOrStartsOver) {
    Planner p;
    p.start({inRounds(onColor(cursor(1, 20ms, 5ms, 3), ScreenRule::Is, false))}, at(0));
    p.setSamples({{1, kRed}}, at(0));
    CHECK_EQ(p.plan(at(0)).size(), 3u);  // La série, pas plus.
    CHECK(p.plan(at(100)).empty());
    p.setSamples({{1, kRed}}, at(400));
    CHECK_EQ(p.plan(at(440)).size(), 3u);

    // Partie après un seul clic : à son retour, trois clics, pas les deux qui manquaient.
    p.start({inRounds(onColor(cursor(1, 200ms, 5ms, 3), ScreenRule::Is, false))}, at(0));
    p.setSamples({{1, kRed}}, at(0));
    CHECK_EQ(p.plan(at(0)).size(), 1u);
    p.setSamples({{1, kBlue}}, at(100));
    CHECK(!p.nextDue());
    p.setSamples({{1, kRed}}, at(1000));
    int clicks = 0;
    for (int ms = 1000; ms < 2400; ms += 10) clicks += static_cast<int>(p.plan(at(ms)).size());
    CHECK_EQ(clicks, 3);
    CHECK(!p.finished());
}

TEST(changingTheCountingStartsFromZero) {
    CursorPlan total = onColor(cursor(1, 20ms, 5ms, 2), ScreenRule::Is, false);
    Planner p;
    p.start({total}, at(0));
    p.setSamples({{1, kRed}}, at(0));
    CHECK_EQ(p.plan(at(0)).size(), 2u);
    CHECK(p.finished());
    p.update({inRounds(total)}, at(100));
    CHECK(!p.finished());
    CHECK_EQ(p.plan(at(110)).size(), 2u);
    p.update({total}, at(200));
    p.setSamples({{1, kRed}}, at(400));
    CHECK_EQ(p.plan(at(440)).size(), 2u);
    CHECK(p.finished());
}

TEST(aCancelledRoundIsDoneAgain) {
    Planner p;
    p.start({inRounds(onColor(cursor(1, 20ms, 5ms, 3), ScreenRule::Is, false))}, at(0));
    p.setSamples({{1, kRed}}, at(0));
    const std::size_t first = p.plan(at(0)).size();
    CHECK_EQ(first, 3u);
    p.rollback(at(22), at(300));  // Seul le premier appui a eu lieu.
    p.setSamples({{1, kRed}}, at(290));
    std::size_t clicks = 0;
    for (int ms = 300; ms < 700; ms += 10) clicks += p.plan(at(ms)).size();
    CHECK_EQ(clicks, 2u);
}

// ==== Planner : image ====

TEST(clicksLandOnThePicture) {
    CursorPlan c = onColor(cursor(1, 50ms, 10ms), ScreenRule::Is, true);
    c.watch.target = Target::Image;
    c.watch.image = 1;
    c.watch.likeness = 90;
    Planner p;
    p.start({c}, at(0));
    CHECK(!p.nextDue());
    p.setSamples({{1, 0, 0.89f, {500, 600}}}, at(0));
    CHECK(p.plan(at(20)).empty());  // Pas assez ressemblante.
    p.setSamples({{1, 0, 0.97f, {500, 600}}}, at(100));
    auto strokes = p.plan(at(140));
    CHECK_EQ(strokes.size(), 1u);
    CHECK(strokes[0].at == (Point{500, 600}));
    p.setSamples({{1, 0, 0.95f, {80, 90}}}, at(600));  // Elle s'est déplacée : le clic suit.
    strokes = p.plan(at(640));
    CHECK_EQ(strokes.size(), 1u);
    CHECK(strokes[0].at == (Point{80, 90}));

    // Un glissement part d'elle, et garde sa longueur.
    c.swipe = Swipe{c.at + Point{0, -300}, 0ms, 0ms};
    c.press = 200ms;
    p.start({c}, at(0));
    p.setSamples({{1, 0, 1.f, {400, 1000}}}, at(0));
    strokes = p.plan(at(20));
    CHECK_EQ(strokes.size(), 1u);
    CHECK(strokes[0].at == (Point{400, 1000}) && strokes[0].swipe->to == (Point{400, 700}));

    // En clic direct aussi.
    c.swipe.reset();
    c.press = 0ms;
    c.method = ClickMethod::Direct;
    p.start({c}, at(0));
    p.setSamples({{1, 0, 1.f, {321, 654}}}, at(0));
    const auto direct = p.planDirect(at(20));
    CHECK_EQ(direct.size(), 1u);
    CHECK(direct[0].at == (Point{321, 654}));
}

TEST(waitingForAPictureToLeave) {
    CursorPlan c = onColor(cursor(1, 50ms, 10ms), ScreenRule::IsNot, true);
    c.watch.target = Target::Image;
    c.watch.image = 1;
    Planner p;
    p.start({c}, at(0));
    p.setSamples({{1, 0, 0.98f, {500, 600}}}, at(0));
    CHECK(p.plan(at(20)).empty());
    p.setSamples({{1, 0, 0.4f, {500, 600}}}, at(100));
    const auto strokes = p.plan(at(140));
    CHECK_EQ(strokes.size(), 1u);
    CHECK(strokes[0].at == c.at);  // Elle n'y est plus : le clic se fait sous le curseur.
}

TEST(anotherPictureForgetsTheOldOne) {
    CursorPlan c = onColor(cursor(1, 50ms, 10ms), ScreenRule::Is, false);
    c.watch.target = Target::Image;
    c.watch.image = 1;
    Planner p;
    p.start({c}, at(0));
    p.setSamples({{1, 0, 1.f, {500, 600}}}, at(0));
    CHECK_EQ(p.plan(at(0)).size(), 2u);
    c.watch.image = 2;
    p.update({c}, at(100));
    CHECK(!p.nextDue());
    p.setSamples({{1, 0, 1.f, {500, 600}}}, at(90));  // Relevé d'avant le changement.
    CHECK(!p.nextDue());
}

// ==== Planner : texte ====

TEST(clicksLandOnTheText) {
    CursorPlan c = onColor(cursor(1, 50ms, 10ms), ScreenRule::Is, true);
    c.watch.target = Target::Text;
    c.watch.text = "Acheter";
    Planner p;
    p.start({c}, at(0));
    ScreenSample seen;
    seen.cursorId = 1;
    p.setSamples({seen}, at(0));
    CHECK(p.plan(at(20)).empty());
    seen.score = 1;
    seen.at = {300, 400};
    p.setSamples({seen}, at(100));
    const auto strokes = p.plan(at(140));
    CHECK_EQ(strokes.size(), 1u);
    CHECK(strokes[0].at == (Point{300, 400}));
}

TEST(anotherTextForgetsTheOldOne) {
    CursorPlan c = onColor(cursor(1, 50ms, 10ms), ScreenRule::Is, false);
    c.watch.target = Target::Text;
    c.watch.text = "Acheter";
    ScreenSample seen;
    seen.cursorId = 1;
    seen.score = 1;
    seen.number = 5000;
    for (const int change : {0, 1, 2}) {
        Planner p;
        p.start({c}, at(0));
        p.setSamples({seen}, at(0));
        CHECK(!p.plan(at(0)).empty());
        CursorPlan next = c;
        if (change == 0) next.watch.text = "Vendre";
        if (change == 1) next.watch.readsNumber = true;
        if (change == 2) next.watch.zone = {0.1f, 0.1f, 0.2f, 0.1f};
        p.update({next}, at(100));
        CHECK(!p.nextDue());
        p.setSamples({seen}, at(90));  // Une lecture d'avant le changement.
        CHECK(!p.nextDue());
        p.setSamples({seen}, at(110));
        CHECK(p.nextDue().has_value());
    }
}

TEST(clicksWaitForTheNumber) {
    for (const ScreenRule rule : {ScreenRule::Is, ScreenRule::IsNot}) {
        const bool from = rule == ScreenRule::Is;
        CursorPlan c = onColor(cursor(1, 50ms, 10ms), rule, true);
        c.watch.target = Target::Text;
        c.watch.text = "950";
        c.watch.readsNumber = true;
        c.watch.limit = 1000;
        Planner p;
        p.start({c}, at(0));
        ScreenSample seen;
        seen.cursorId = 1;
        p.setSamples({seen}, at(0));
        CHECK(p.plan(at(20)).empty());  // Illisible : jamais de clic.
        seen.number = from ? 999.9 : 1000.1;
        p.setSamples({seen}, at(100));
        CHECK(p.plan(at(140)).empty());
        seen.number = 1000;  // Atteint pile : oui, dans les deux sens.
        p.setSamples({seen}, at(200));
        const auto strokes = p.plan(at(240));
        CHECK_EQ(strokes.size(), 1u);
        CHECK(strokes[0].at == c.at);  // Sous le curseur, pas sur le nombre.
    }
}

// ==== Planner : fin ====

TEST(limitsAreExact) {
    Phone phone({cursor(1, 10ms, 5ms, 7), cursor(2, 0ms, 0ms, 45), cursor(3, 1000ms, 0ms, 3)});
    CHECK(!phone.planner.finished());
    phone.runUntil(100'000);
    CHECK_EQ(phone.count(1), 7u);
    CHECK_EQ(phone.count(2), 45u);
    CHECK_EQ(phone.count(3), 3u);
    CHECK(phone.planner.finished());
    CHECK(phone.planner.plan(phone.now).empty());
}

TEST(finishedWaitsForTheLastFollower) {
    Planner p;
    p.start({cursor(1, 100ms, 10ms, 1), follower(2, 1, 2s), follower(3, 2)}, at(0));
    CHECK_EQ(p.plan(at(0)).size(), 1u);
    CHECK(!p.finished());
    CHECK_EQ(msOf(*p.nextDue()), 2010);
    CHECK(ids(p.plan(at(2010))) == (std::vector<int>{2, 3}));
    CHECK(p.finished());
    CHECK(!p.nextDue());

    // Le suiveur a fini, pas celui qu'il suit.
    CursorPlan once = follower(2, 1);
    once.limit = 1;
    p.start({cursor(1, 100ms), once, follower(3, 2)}, at(0));
    CHECK_EQ(p.plan(at(0)).size(), 3u);
    CHECK_EQ(p.plan(at(100)).size(), 1u);
    CHECK(!p.finished());

    // Un curseur bloqué par la couleur attend, mais n'a pas fini.
    p.start({onColor(cursor(1, 100ms, 0ms, 1), ScreenRule::Is, true), follower(2, 1)}, at(0));
    CHECK(p.plan(at(0)).empty());
    CHECK(!p.finished());

    p.start({}, at(0));
    CHECK(p.finished());
    CHECK(!p.nextDue());
}

// ==== Planner : retour en arrière et réglages ====

TEST(rollbackReplaysTheWholeGesture) {
    Planner p;
    p.start({cursor(1, 20ms, 5ms, 4), follower(2, 1, 0ms, 2ms), cursor(3, 5s, 5ms)},
            at(0));
    const auto first = p.plan(at(0));
    CHECK_EQ(first.size(), 7u);
    p.rollback(at(0), at(400));
    CHECK_EQ(msOf(*p.nextDue()), 400);
    CHECK(ids(p.plan(at(400))) == ids(first));
    p.rollback(at(400), at(500));
    p.rollback(at(650), at(700));  // Plus aucun geste à annuler : seule la reprise change.
    CHECK_EQ(msOf(*p.nextDue()), 700);
    // Le quatrième clic reste à faire : rien n'a été compté deux fois.
    CHECK_EQ(p.plan(at(700)).size(), 7u);
    CHECK(ids(p.plan(at(800))) == (std::vector<int>{1, 2}));
}

TEST(rollbackKeepsDistantDuesAndNewColors) {
    Planner p;
    p.start({onColor(cursor(1, 100ms), ScreenRule::Is, true), cursor(2, 1h)}, at(0));
    p.plan(at(0));
    CHECK_EQ(msOf(*p.nextDue()), 3'600'000);
    p.setSamples({{1, kRed}}, at(10));
    p.rollback(at(0), at(400));
    CHECK(ids(p.plan(at(400))) == (std::vector<int>{1, 2}));
    p.setSamples({{1, kRed}}, at(500));
    p.plan(at(510));
    p.setSamples({{1, kBlue}}, at(560));  // Pendant le geste qui sera annulé.
    p.rollback(at(510), at(900));
    CHECK(p.plan(at(900)).empty());
    CHECK_EQ(msOf(*p.nextDue()), 400 + 3'600'000);
}

TEST(rollbackBeforeAnyGestureIsHarmless) {
    Planner p;
    p.start({cursor(1, 100ms)}, at(0));
    p.rollback(at(20), at(50));
    CHECK_EQ(msOf(*p.nextDue()), 50);
}

namespace {

std::int64_t countOf(const std::vector<Stroke>& strokes, int id) {
    const auto all = ids(strokes);
    return std::count(all.begin(), all.end(), id);
}

}  // namespace

TEST(clicksMadeBeforeATouchStayCounted) {
    // Un appui de 30 s, et dix clics de l'autre curseur dans le même geste.
    const ClickPlan plan{cursor(1, 1h, 30s), cursor(2, 1000ms, 10ms, 10)};
    Planner p;
    p.start(plan, at(0));
    CHECK_EQ(countOf(p.plan(at(0)), 2), 10);
    p.rollback(at(9500), at(9900));
    CHECK(ids(p.plan(at(9900))) == (std::vector<int>{1}));  // Les dix clics sont faits.

    p.start(plan, at(0));
    p.plan(at(0));
    p.rollback(at(4010), at(4400));  // Le cinquième appui se terminait juste là : à refaire.
    CHECK_EQ(msOf(*p.nextDue()), 4400);
    const auto rest = p.plan(at(4400));
    CHECK_EQ(countOf(rest, 1), 1);
    CHECK_EQ(countOf(rest, 2), 6);
    CHECK_EQ(rest[2].start.count(), 1000);
    p.rollback(at(4400 + 5011), at(9900));  // Annulé deux fois de suite.
    CHECK_EQ(countOf(p.plan(at(9900)), 2), 0);
}

TEST(aFollowerRemembersWhatItSawBeforeATouch) {
    const ClickPlan plan{cursor(1, 1h, 30s), cursor(2, 1000ms, 10ms), follower(3, 2, 100ms)};
    Planner p;
    p.start(plan, at(0));
    p.plan(at(0));
    // Le curseur suivi a cliqué à 2000, le suiveur n'a pas eu le temps : son clic reste dû.
    p.rollback(at(2050), at(2060));
    auto strokes = p.plan(at(2060));
    CHECK_EQ(strokes[1].cursorId, 3);
    CHECK_EQ(strokes[1].start.count(), 50);  // Dû à 2110, comme avant.
    CHECK_EQ(strokes[2].cursorId, 2);
    CHECK_EQ(strokes[2].start.count(), 940);
    p.start(plan, at(0));
    p.plan(at(0));
    // Interrompu pendant l'appui de 2000 : le suiveur attend qu'il soit refait.
    p.rollback(at(2005), at(2400));
    strokes = p.plan(at(2400));
    CHECK_EQ(strokes[1].cursorId, 2);
    CHECK_EQ(strokes[2].cursorId, 3);
    CHECK_EQ(strokes[2].start.count(), 110);
}

TEST(aFollowerInterruptedDuringItsPressStartsAgain) {
    Planner p;
    p.start({cursor(1, 1000ms, 10ms), follower(2, 1, 0ms, 2500ms)}, at(0));
    CHECK(ids(p.plan(at(0))) == (std::vector<int>{1, 2, 1, 1}));
    // Le clic de 1 à 1000 est fait, mais l'appui de 2 non : une seule échéance, tout de suite.
    p.rollback(at(1500), at(1900));
    CHECK_EQ(msOf(*p.nextDue()), 1900);
    CHECK(ids(p.plan(at(1900))) == (std::vector<int>{2, 1, 1, 1}));
}

TEST(aTouchDoesNotRedrawRandomWaits) {
    CursorPlan random = cursor(2, 300ms, 5ms);
    random.intervalUpTo = 900ms;
    Planner p;
    p.start({cursor(1, 1h, 10s), random}, at(0));
    std::vector<std::int64_t> starts;
    for (const Stroke& s : p.plan(at(0))) {
        if (s.cursorId == 2) starts.push_back(s.start.count());
    }
    CHECK(starts.size() > 6);
    p.rollback(at(starts[3] + 6), at(starts[3] + 7));
    p.update({random}, at(starts[3] + 7));  // Sans l'appui long, seul reste ce qu'on observe.
    CHECK_EQ(msOf(*p.nextDue()), starts[4]);
}

TEST(aSettingChangedDuringATouchedGesture) {
    const CursorPlan hold = cursor(1, 1h, 30s);
    Planner p;
    p.start({hold, cursor(2, 1000ms, 10ms)}, at(0));
    p.plan(at(0));
    p.update({hold, cursor(2, 60s, 10ms)}, at(3500));
    p.rollback(at(4500), at(4600));
    p.update({cursor(2, 60s, 10ms)}, at(4600));
    CHECK_EQ(msOf(*p.nextDue()), 5000);  // Le nouvel intervalle ne compte pas les clics passés.

    // Retiré puis remis pendant le geste : il repart de zéro, comme hors d'un geste.
    p.start({hold, cursor(2, 1000ms, 10ms, 5)}, at(0));
    p.plan(at(0));
    p.update({hold}, at(2400));
    p.update({hold, cursor(2, 1000ms, 10ms, 5)}, at(2500));
    p.rollback(at(4500), at(4600));
    CHECK_EQ(countOf(p.plan(at(4600)), 2), 5);
}

TEST(updateKeepsProgress) {
    Planner p;
    p.start({cursor(1, 1000ms, 0ms, 3), cursor(2, 1000ms)}, at(0));
    p.plan(at(0));
    p.plan(at(1000));
    // 2 disparaît, 3 arrive et clique tout de suite, 1 garde son compte et son échéance.
    p.update({cursor(3, 1000ms), cursor(1, 1000ms, 0ms, 3)}, at(1500));
    CHECK(ids(p.plan(at(1500))) == (std::vector<int>{3}));
    CHECK_EQ(msOf(*p.nextDue()), 2000);
    CHECK(ids(p.plan(at(2000))) == (std::vector<int>{1}));
    CHECK(ids(p.plan(at(3000))) == (std::vector<int>{3}));  // 1 a fait ses trois clics.
    p.update({cursor(1, 1000ms, 0ms, 4)}, at(3100));        // La limite est relevée.
    CHECK(!p.finished());
    CHECK_EQ(p.plan(at(3100)).size(), 1u);
    CHECK(p.finished());
}

TEST(aShorterIntervalActsAtOnce) {
    Planner p;
    p.start({cursor(1, 10h)}, at(0));
    p.plan(at(0));
    p.update({cursor(1, 50ms)}, at(5000));
    CHECK_EQ(msOf(*p.nextDue()), 5050);
    p.plan(at(5050));
    p.update({cursor(1, 10h)}, at(5060));
    CHECK_EQ(msOf(*p.nextDue()), 5150);  // Allonger ne retarde pas le clic déjà prévu.
    p.plan(at(5150));
    CHECK_EQ(msOf(*p.nextDue()), 5150 + 36'000'000);
}

TEST(updateDuringAGestureSurvivesItsRollback) {
    Planner p;
    p.start({cursor(1, 1000ms, 10ms, 5), cursor(2, 1000ms, 10ms)}, at(0));
    p.plan(at(0));
    p.update({cursor(1, 1000ms, 20ms, 5), cursor(3, 1000ms, 10ms)}, at(5));
    p.rollback(at(5), at(400));
    const auto strokes = p.plan(at(400));
    CHECK(ids(strokes) == (std::vector<int>{1, 3}));
    CHECK_EQ(strokes[0].press.count(), 20);
}

TEST(changingWhoIsFollowed) {
    Planner p;
    p.start({cursor(1, 1000ms, 10ms), follower(2, 1, 500ms)}, at(0));
    p.plan(at(0));
    p.update({cursor(1, 1000ms, 10ms), cursor(2, 1000ms, 5ms)}, at(100));
    CHECK_EQ(msOf(*p.nextDue()), 100);  // Redevenu autonome : dû tout de suite.
    CHECK(ids(p.plan(at(100))) == (std::vector<int>{2}));
    p.update({cursor(1, 1000ms, 10ms), follower(2, 1)}, at(200));
    CHECK_EQ(msOf(*p.nextDue()), 1000);  // De nouveau suiveur : il attend le prochain clic de 1.
    CHECK(ids(p.plan(at(1000))) == (std::vector<int>{1, 2}));
    p.update({cursor(1, 1000ms, 10ms), follower(2, 1, 10h)}, at(1500));
    p.plan(at(2000));
    p.update({cursor(1, 1000ms, 10ms), follower(2, 1, 20ms)}, at(2005));
    CHECK_EQ(msOf(*p.nextDue()), 2030);  // Compté depuis la fin du clic de 1, à 2010.
    p.update({follower(2, 1, 20ms)}, at(2020));
    CHECK(!p.nextDue());  // Le curseur suivi a disparu.
    CHECK(p.finished());
}

TEST(aMovedCursorNeedsANewCapture) {
    CursorPlan c = onColor(cursor(1, 100ms), ScreenRule::Is, true);
    Planner p;
    p.start({c}, at(0));
    p.setSamples({{1, kRed}}, at(10));
    CHECK(p.nextDue().has_value());
    c.at.x += 5;
    p.update({c}, at(20));
    CHECK(!p.nextDue());
    p.setSamples({{1, kRed}}, at(15));  // Capturée avant le déplacement : l'ancienne position.
    CHECK(!p.nextDue());
    p.setSamples({{1, kRed}}, at(30));
    CHECK(p.nextDue().has_value());
}

// ==== Planner : invariants sur des plans tirés au hasard ====

namespace {

// Rejoue ce que fait le moteur au hasard, et vérifie chaque clic avec ses propres comptes,
// tenus sans rien partager avec le Planner.
class RandomRun {
public:
    explicit RandomRun(std::uint32_t seed) : random_(seed) {
        plan_ = randomPlan();
        planner_.start(plan_, now_);
    }

    void run(int steps) {
        for (int i = 0; i < steps && !planner_.finished(); ++i) step();
        if (planner_.finished()) {
            CHECK(!planner_.nextDue());
            CHECK(planner_.plan(now_).empty());
        }
    }

private:
    struct Reading {
        std::uint32_t rgb;
        Time at;
    };
    struct Done {
        int id;
        Time start;
        Time end;
    };

    int pick(int lo, int hi) { return std::uniform_int_distribution(lo, hi)(random_); }
    bool chance(int percent) { return pick(1, 100) <= percent; }
    Millis oneOf(std::initializer_list<int> values) {
        return Millis{*(values.begin() + pick(0, static_cast<int>(values.size()) - 1))};
    }

    CursorPlan randomCursor(int id) {
        CursorPlan c = cursor(id, oneOf({0, 1, 7, 16, 50, 100, 333, 5000, 3'600'000}),
                              oneOf({0, 0, 0, 1, 20, 100, 101, 700, 5000, 60'000, 90'000}));
        if (chance(30)) c.intervalUpTo = c.interval + oneOf({-1, 1, 40, 900});
        if (chance(30)) c.limit = pick(1, 25);
        if (chance(30)) {
            (chance(60) ? c.after : c.before) = pick(1, 12);  // Parfois absent, lui-même, ou en boucle.
            c.linkDelay = oneOf({0, 0, 3, 40, 500, 20'000});
            if (chance(30)) c.linkDelayUpTo = c.linkDelay + oneOf({-1, 1, 40, 900});
        }
        if (withColors_ && chance(30)) {
            c = onColor(c, chance(50) ? ScreenRule::Is : ScreenRule::IsNot, chance(50));
        }
        return c;
    }

    ClickPlan randomPlan() {
        ClickPlan plan;
        const int count = chance(10) ? 30 : pick(1, 8);
        for (int id = 1; id <= count; ++id) {
            if (chance(90)) plan.push_back(randomCursor(id));
        }
        std::shuffle(plan.begin(), plan.end(), random_);
        return plan;
    }

    void step() {
        if (withColors_ && chance(60)) capture(now_ - Millis{pick(0, 80)});
        const auto due = planner_.nextDue();
        if (!withColors_) CHECK(due.has_value());  // Pas fini : quelque chose est prévu.
        if (due) now_ = std::max(now_, *due);
        // Le système réveille un thread un peu tard, et pas sur une milliseconde ronde.
        now_ += std::chrono::microseconds{chance(80) ? pick(0, 3000) : pick(0, 2'000'000)};

        const auto strokes = planner_.plan(now_);
        checkGesture(strokes, maxStrokes_);
        if (strokes.empty()) {
            const auto next = planner_.nextDue();
            CHECK(!next || *next > now_);
            CHECK(withColors_);
            now_ += 100ms;
            return;
        }
        const std::vector<Done> before = done_;
        for (const Stroke& s : strokes) checkClick(s);

        const Time sent = now_;
        const Millis length = Gesture{0, strokes}.length() + kOverhead;
        now_ += length;
        if (withColors_ && chance(30)) capture(sent + Millis{pick(0, 100)});
        if (chance(10)) changePlan(sent);
        if (chance(15)) {
            now_ = sent + Millis{pick(0, static_cast<int>(length.count()))};
            done_ = before;
            for (const Stroke& s : strokes) {
                const Done click{s.cursorId, sent + s.start, sent + s.end()};
                if (click.end < now_) done_.push_back(click);
            }
            paceFrom_.clear();
            planner_.rollback(now_, now_ + 400ms);
            const auto next = planner_.nextDue();
            CHECK(!next || *next >= now_ + 400ms);
        }
        forgetRemovedCursors();
    }

    void capture(Time when) {
        std::vector<ScreenSample> samples;
        for (const CursorPlan& c : plan_) {
            if (c.watch.rule == ScreenRule::Off || chance(10)) continue;
            const std::uint32_t rgb = chance(70) ? kRed : kBlue;
            samples.push_back({c.id, rgb});
            const auto known = readings_.find(c.id);
            if (known == readings_.end() || known->second.at <= when) readings_[c.id] = {rgb, when};
        }
        planner_.setSamples(samples, when);
    }

    void changePlan(Time when) {
        for (CursorPlan& c : plan_) {
            const Point position = c.at;
            if (chance(30)) c = randomCursor(c.id);
            c.at = position;
        }
        if (plan_.size() > 1 && chance(30)) plan_.pop_back();
        const int added = pick(1, 30);
        if (!find(added)) plan_.push_back(randomCursor(added));
        planner_.update(plan_, when);
        paceFrom_.clear();
        relinked_ = true;
    }

    void forgetRemovedCursors() {
        std::erase_if(done_, [this](const Done& d) { return !find(d.id); });
        std::erase_if(readings_, [this](const auto& r) { return !find(r.first); });
    }

    const CursorPlan* find(int id) const {
        const auto it = std::find_if(plan_.begin(), plan_.end(),
                                     [id](const CursorPlan& c) { return c.id == id; });
        return it == plan_.end() ? nullptr : &*it;
    }

    void checkClick(const Stroke& stroke) {
        const CursorPlan* c = find(stroke.cursorId);
        CHECK(c != nullptr);
        if (!c) return;
        const Done click{c->id, now_ + stroke.start, now_ + stroke.end()};
        const Done* last = nullptr;
        std::int64_t count = 0;
        for (const Done& d : done_) {
            if (d.id != c->id) continue;
            last = &d;
            ++count;
        }
        if (last) CHECK(click.start >= last->end + 1ms);
        CHECK(c->limit == 0 || count < c->limit);
        CHECK(stroke.press <= kMaxGestureLength);
        if (c->after != 0) checkFollower(*c, click, last);
        if (c->before != 0) checkPreceding(*c, last);
        checkPreceded(*c, click, last);
        const bool preceded = std::any_of(plan_.begin(), plan_.end(),
                                          [&](const CursorPlan& p) { return p.before == c->id; });
        if (c->after == 0 && c->before == 0 && !preceded) checkPace(*c, click);
        if (c->watch.rule != ScreenRule::Off) checkColor(*c, click, last);
        done_.push_back(click);
        ++clicks;
    }

    // Un clic du curseur suivi depuis le dernier clic du suiveur, et le délai écoulé.
    void checkFollower(const CursorPlan& c, const Done& click, const Done* last) {
        CHECK(c.after != c.id);
        CHECK(std::any_of(done_.begin(), done_.end(), [&](const Done& d) {
            return d.id == c.after && (!last || d.start >= last->start) &&
                   d.end + c.linkDelay <= click.start;
        }));
    }

    // Un clic de l'autre entre deux des siens.
    void checkPreceding(const CursorPlan& c, const Done* last) {
        CHECK(c.before != c.id && find(c.before));
        if (!last || relinked_) return;
        CHECK(std::any_of(done_.begin(), done_.end(), [&](const Done& d) {
            return d.id == c.before && d.start > last->start;
        }));
    }
    // Celui qu'on précède attend le délai demandé.
    void checkPreceded(const CursorPlan& c, const Done& click, const Done* last) {
        if (relinked_) return;
        for (const CursorPlan& p : plan_) {
            if (p.before != c.id) continue;
            for (const Done& d : done_) {
                if (d.id != p.id || (last && d.start < last->start)) continue;
                CHECK(click.start >= d.end + std::min(p.linkDelay, std::max(p.linkDelayUpTo, p.linkDelay)));
            }
        }
    }

    // Sur n'importe quelle durée, au plus un clic d'avance sur l'intervalle demandé.
    void checkPace(const CursorPlan& c, const Done& click) {
        const auto [entry, first] = paceFrom_.try_emplace(c.id, Pace{click.start, 0});
        Pace& pace = entry->second;
        if (first) return;
        CHECK(click.start >= pace.since + c.interval * pace.clicks);
        ++pace.clicks;
    }

    void checkColor(const CursorPlan& c, const Done& click, const Done* last) {
        const auto reading = readings_.find(c.id);
        CHECK(reading != readings_.end());
        if (reading == readings_.end()) return;
        CHECK(click.start - reading->second.at < 1500ms);
        CHECK((reading->second.rgb == kRed) == (c.watch.rule == ScreenRule::Is));
        if (c.watch.recheck && last) CHECK(reading->second.at > last->end);
    }

    struct Pace {
        Time since;
        std::int64_t clicks;
    };

    std::mt19937 random_;
    bool withColors_ = chance(50);
    bool relinked_ = false;  // Les liens ont changé : les clics d'avant ne se comparent plus.
    std::size_t maxStrokes_ = chance(50) ? kOldMaxStrokes : kMaxStrokes;
    Time now_ = at(0);
    ClickPlan plan_;
    Planner planner_{maxStrokes_, static_cast<std::uint32_t>(random_())};
    std::vector<Done> done_;
    std::map<int, Reading> readings_;
    std::map<int, Pace> paceFrom_;

public:
    std::int64_t clicks = 0;
};

}  // namespace

TEST(randomPlansKeepTheRules) {
    std::int64_t clicks = 0;
    for (std::uint32_t seed = 1; seed <= 3000; ++seed) {
        RandomRun run(seed);
        const int before = testing::failures();
        run.run(40);
        clicks += run.clicks;
        if (testing::failures() != before) {
            std::printf("  graine %u\n", seed);
            break;
        }
    }
    std::printf("plans au hasard : %lld clics verifies\n", static_cast<long long>(clicks));
    CHECK(clicks > 100'000);
}

TEST(everyLimitedPlanEnds) {
    std::mt19937 random(7);
    const auto pick = [&](int lo, int hi) { return std::uniform_int_distribution(lo, hi)(random); };
    for (int round = 0; round < 500; ++round) {
        ClickPlan plan;
        const int count = pick(1, 10);
        for (int id = 1; id <= count; ++id) {
            CursorPlan c = cursor(id, Millis{pick(0, 200)}, Millis{pick(0, 150)}, pick(1, 30));
            if (id > 1 && pick(0, 2) == 0) c.after = pick(1, id - 1);  // Sans boucle.
            c.linkDelay = Millis{pick(0, 100)};
            plan.push_back(c);
        }
        Phone phone(plan);
        phone.runUntil(3'600'000);
        CHECK(phone.planner.finished());
        for (const CursorPlan& c : plan) {
            const auto done = static_cast<std::int64_t>(phone.count(c.id));
            if (c.after == 0) CHECK_EQ(done, c.limit);
            if (c.after != 0) {
                CHECK(done >= 1 && done <= c.limit);
                CHECK(phone.count(c.id) <= phone.count(c.after));
            }
        }
    }
}

TEST(limitsStayExactThroughCancellations) {
    std::mt19937 random(11);
    const auto pick = [&](int lo, int hi) { return std::uniform_int_distribution(lo, hi)(random); };
    for (int round = 0; round < 500; ++round) {
        ClickPlan plan;
        const int count = pick(1, 8);
        for (int id = 1; id <= count; ++id) {
            const Millis press{pick(0, 3) == 0 ? pick(101, 8000) : pick(0, 60)};
            CursorPlan c = cursor(id, Millis{pick(0, 1500)}, press, pick(1, 20));
            c.intervalUpTo = Millis{pick(0, 2000)};
            if (id > 1 && pick(0, 2) == 0) c.after = pick(1, id - 1);
            c.linkDelay = Millis{pick(0, 300)};
            plan.push_back(c);
        }
        Planner p(kMaxStrokes, static_cast<std::uint32_t>(round));
        p.start(plan, at(0));
        std::map<int, std::int64_t> done;  // Ce que l'écran a vraiment reçu.
        Time now = at(0);
        for (int step = 0; step < 5000 && !p.finished(); ++step) {
            now = std::max(now, *p.nextDue());
            const auto strokes = p.plan(now);
            const Millis length = Gesture{0, strokes}.length() + kOverhead;
            const bool cancelled = pick(0, 2) == 0;
            const Millis played = cancelled ? Millis{pick(0, static_cast<int>(length.count()))}
                                            : length;
            for (const Stroke& s : strokes) done[s.cursorId] += s.end() < played ? 1 : 0;
            if (cancelled) p.rollback(now + played, now + played + 400ms);
            now += played;
        }
        CHECK(p.finished());
        for (const CursorPlan& c : plan) {
            if (c.after == 0) CHECK_EQ(done[c.id], c.limit);
            if (c.after != 0) {
                CHECK(done[c.id] >= 1 && done[c.id] <= std::min(c.limit, done[c.after]));
            }
        }
    }
}

// ==== Planner : clics directs ====

namespace {

CursorPlan direct(int id, Millis interval, std::int64_t limit = 0) {
    CursorPlan c = cursor(id, interval, 0ms, limit);
    c.method = ClickMethod::Direct;
    return c;
}

CursorPlan directFollower(int id, int leader, Millis delay = 0ms) {
    CursorPlan c = follower(id, leader, delay);
    c.method = ClickMethod::Direct;
    return c;
}

// Un téléphone où gestes et clics directs se mêlent. Il tient ses propres comptes de ce que les
// applis ont vraiment reçu, et vérifie chaque clic sans rien demander au Planner.
class MixedPhone {
public:
    struct Answer {
        Millis after;
        DirectResult result;
    };
    struct Tap {
        int id;
        bool finger;
        Time start;
        Time end;
    };

    std::function<Answer(int id)> answer = [](int) { return Answer{4ms, DirectResult::Clicked}; };
    // Durée jouée d'un geste avant que l'utilisateur ne l'annule ; vide = jusqu'au bout.
    std::function<std::optional<Millis>(Millis length)> cancel =
        [](Millis) { return std::nullopt; };
    Millis cancelPause{400};
    std::vector<Tap> taps;
    std::vector<std::pair<int, Time>> asked;
    int gestures = 0;
    Time now = at(0);

    explicit MixedPhone(ClickPlan plan, std::size_t maxStrokes = kMaxStrokes,
                        std::uint32_t seed = 1)
        : planner_(maxStrokes, seed), plan_(std::move(plan)), maxStrokes_(maxStrokes) {
        planner_.start(plan_, now);
    }

    void restart(ClickPlan plan) {
        for (Asked& a : pending_) a.counts = false;
        flight_.reset();
        taps.clear();
        fallbackUntil_.clear();
        owed_.clear();
        quietUntil_.clear();
        readings_.clear();
        plan_ = std::move(plan);
        updated_ = false;
        planner_.start(plan_, now);
    }
    void update(ClickPlan plan) {
        for (Asked& a : pending_) {
            if (!find(plan, a.id)) a.counts = false;
        }
        std::erase_if(taps, [&](const Tap& t) { return !find(plan, t.id); });
        std::erase_if(quietUntil_, [&](const auto& q) { return !find(plan, q.first); });
        std::erase_if(fallbackUntil_, [&](const auto& f) { return !find(plan, f.first); });
        plan_ = std::move(plan);
        updated_ = true;
        planner_.update(plan_, now);
    }
    void forgetFallback(int id) { fallbackUntil_.erase(id); }
    void brief(bool on) {
        brief_ = on;
        planner_.setBriefGestures(on);
    }
    void capture(int id, std::uint32_t rgb, Time when) {
        const auto known = readings_.find(id);
        if (known == readings_.end() || known->second.second <= when) readings_[id] = {rgb, when};
        planner_.setSamples({{id, rgb}}, when);
    }
    void pauseFingers(Millis duration) { fingersFrom_ = now + duration; }

    const ClickPlan& plan() const { return plan_; }
    bool finished() const { return !flight_ && planner_.finished(); }
    std::int64_t count(int id) const {
        return std::count_if(taps.begin(), taps.end(), [id](const Tap& t) { return t.id == id; });
    }
    std::vector<Tap> of(int id) const {
        std::vector<Tap> own;
        std::copy_if(taps.begin(), taps.end(), std::back_inserter(own),
                     [id](const Tap& t) { return t.id == id; });
        return own;
    }

    void runUntil(std::int64_t end) {
        while (step(at(end))) {
        }
        now = std::max(now, at(end));
    }
    // Va au prochain événement ; faux s'il n'y en a plus avant `end`.
    bool step(Time end) {
        std::optional<Time> next;
        const auto consider = [&](std::optional<Time> t) {
            if (t && (!next || *t < *next)) next = t;
        };
        for (const Asked& a : pending_) consider(a.answeredAt);
        if (flight_) consider(flight_->end);
        consider(planner_.nextDirectDue());
        if (!flight_ && planner_.nextDue()) consider(std::max(*planner_.nextDue(), fingersFrom_));
        if (!next || *next >= end) return false;
        now = std::max(now, *next);

        deliverAnswers();
        landGesture();
        sendDirect();
        if (!flight_ && now >= fingersFrom_) sendGesture();
        return true;
    }

private:
    struct Asked {
        int id;
        Time at;
        Time answeredAt;
        DirectResult result;
        bool counts;  // Faux après un redémarrage, un retrait, ou six secondes de silence.
    };
    struct Flight {
        Time sent;
        Time end;
        bool cancelled;
    };

    static const CursorPlan* find(const ClickPlan& plan, int id) {
        const auto it = std::find_if(plan.begin(), plan.end(),
                                     [id](const CursorPlan& c) { return c.id == id; });
        return it == plan.end() ? nullptr : &*it;
    }

    void deliverAnswers() {
        for (Asked& a : pending_) {
            if (a.counts && a.at + 6s <= now && a.answeredAt > now) {
                a.counts = false;  // Le Planner s'en rend compte à son prochain planDirect().
                record(a, now, DirectResult::NoAnswer);
            }
        }
        // Dans un ordre quelconque : celui des demandes n'est pas celui des réponses.
        for (const Asked& a : std::vector<Asked>(pending_)) {
            if (a.answeredAt > now) continue;
            if (a.counts) record(a, now, a.result);
            planner_.answerDirect(a.id, a.result, now);
        }
        std::erase_if(pending_, [this](const Asked& a) { return a.answeredAt <= now; });
    }
    void record(const Asked& a, Time when, DirectResult result) {
        if (result == DirectResult::NothingThere) {
            fallbackUntil_[a.id] = when + 3s;
            owed_.insert(a.id);
            return;
        }
        taps.push_back({a.id, false, a.at, std::max(when, a.at)});
        if (result == DirectResult::NoAnswer) quietUntil_[a.id] = std::max(when, a.at) + 1s;
    }

    void landGesture() {
        if (!flight_ || flight_->end > now) return;
        if (flight_->cancelled) {
            std::erase_if(taps, [this](const Tap& t) {
                const bool undone = t.finger && t.start >= flight_->sent && t.end >= now;
                if (undone) owed_.insert(t.id);
                return undone;
            });
            planner_.rollback(now, now + cancelPause);
            fingersFrom_ = std::max(fingersFrom_, now + cancelPause);
        }
        flight_.reset();
    }

    void sendDirect() {
        const auto clicks = planner_.planDirect(now);
        const auto next = planner_.nextDirectDue();
        CHECK(!next || *next > now);
        for (const DirectClick& click : clicks) {
            const CursorPlan& c = *find(plan_, click.cursorId);
            CHECK(c.method == ClickMethod::Direct && c.press <= 100ms);
            CHECK(click.delay >= 0ms && click.delay <= 60ms);
            CHECK_EQ(click.at.x, c.at.x);
            CHECK(now >= fallbackUntil_[c.id]);
            const Time start = now + click.delay;
            checkClick(c, start, false);
            asked.emplace_back(c.id, start);
            if (isPending(c.id, false)) {
                // Une demande de trop : Platform la refuse aussitôt. Admis seulement si la
                // précédente est restée six secondes sans réponse.
                CHECK(oldestPending(c.id) + 6s <= now);
                record({c.id, start, now, DirectResult::NoAnswer, true}, now,
                       DirectResult::NoAnswer);
                planner_.answerDirect(c.id, DirectResult::NoAnswer, now);
                continue;
            }
            const Answer a = answer(c.id);
            pending_.push_back({c.id, start, start + a.after, a.result, true});
        }
    }

    void sendGesture() {
        const auto strokes = planner_.plan(now);
        const auto next = planner_.nextDue();
        CHECK(!strokes.empty() || !next || *next > now);
        checkGesture(strokes, maxStrokes_);
        if (strokes.empty()) return;
        const Millis length = Gesture{0, strokes}.length();
        if (brief_) CHECK(length <= 150ms || strokes.size() == 1);
        for (const Stroke& s : strokes) {
            const CursorPlan& c = *find(plan_, s.cursorId);
            CHECK(c.method == ClickMethod::Finger || c.press > 100ms ||
                  now + s.start < fallbackUntil_[c.id]);
            checkClick(c, now + s.start, true);
            taps.push_back({c.id, true, now + s.start, now + s.end()});
        }
        ++gestures;
        const auto played = cancel(length + kOverhead);
        flight_ = Flight{now, now + played.value_or(length + kOverhead), played.has_value()};
    }

    Time oldestPending(int id) const {
        Time oldest = Time::max();
        for (const Asked& a : pending_) {
            if (a.id == id) oldest = std::min(oldest, a.at);
        }
        return oldest;
    }
    bool isPending(int id, bool counting) const {
        return std::any_of(pending_.begin(), pending_.end(), [&](const Asked& a) {
            return a.id == id && (a.counts || !counting);
        });
    }

    void checkClick(const CursorPlan& c, Time start, bool finger) {
        CHECK(!isPending(c.id, true));
        CHECK(c.limit == 0 || count(c.id) < c.limit);
        CHECK(start >= quietUntil_[c.id]);
        const auto own = of(c.id);
        if (!own.empty()) CHECK(start > own.back().end);
        if (c.watch.rule != ScreenRule::Off) checkColor(c, start, own);
        // Un clic lancé avant un changement de curseur suivi, puis refait : il n'attend plus rien.
        const bool redone = owed_.erase(c.id) > 0;
        if (c.after != 0 && !(redone && updated_)) checkFollower(c, start, finger, own);
        if (!updated_) checkLinks(c, start, finger, own);
        const bool preceded = std::any_of(plan_.begin(), plan_.end(),
                                          [&](const CursorPlan& p) { return p.before == c.id; });
        if (c.after == 0 && c.before == 0 && !preceded && !own.empty() && !updated_) {
            const auto passed = static_cast<std::int64_t>(own.size()) - 1;
            CHECK(start >= own.front().start + c.interval * passed);
        }
    }
    void checkColor(const CursorPlan& c, Time start, const std::vector<Tap>& own) {
        const auto reading = readings_.find(c.id);
        CHECK(reading != readings_.end());
        if (reading == readings_.end()) return;
        CHECK(start - reading->second.second < 1500ms);
        CHECK((reading->second.first == kRed) == (c.watch.rule == ScreenRule::Is));
        if (c.watch.recheck && !own.empty()) CHECK(reading->second.second > own.back().end);
    }
    // « Avant » : pas deux fois de suite, et l'autre attend le délai demandé.
    void checkLinks(const CursorPlan& c, Time start, bool finger, const std::vector<Tap>& own) {
        if (c.before != 0) CHECK(count(c.id) <= count(c.before));
        for (const CursorPlan& p : plan_) {
            if (p.before != c.id) continue;
            for (const Tap& t : of(p.id)) {
                if (!own.empty() && t.start <= own.back().start) continue;
                const bool late = t.finger && !finger && t.end >= fallbackUntil_[c.id];
                CHECK(t.end + (late ? kOverhead : 0ms) + p.linkDelay <= start);
            }
        }
    }
    void checkFollower(const CursorPlan& c, Time start, bool finger, const std::vector<Tap>& own) {
        if (!updated_) CHECK(count(c.id) < count(c.after));
        const auto leader = of(c.after);
        CHECK(std::any_of(leader.begin(), leader.end(), [&](const Tap& t) {
            // Le doigt se lève un peu après l'heure prévue : un suiveur direct doit l'attendre.
            const bool late = t.finger && !finger && t.end >= fallbackUntil_[c.id];
            const bool elapsed = t.end + (late ? kOverhead : 0ms) + c.linkDelay <= start;
            return elapsed && (own.empty() || t.end + kOverhead > own.back().start);
        }));
    }

    Planner planner_;
    ClickPlan plan_;
    std::size_t maxStrokes_;
    bool brief_ = false;
    bool updated_ = false;  // Les comptes d'avant un changement ne se comparent plus.
    Time fingersFrom_ = at(0);
    std::optional<Flight> flight_;
    std::vector<Asked> pending_;
    std::map<int, Time> fallbackUntil_;
    std::map<int, Time> quietUntil_;
    std::set<int> owed_;  // Refusés en direct ou interrompus, à refaire.
    std::map<int, std::pair<std::uint32_t, Time>> readings_;
};

}  // namespace

TEST(directClicksKeepTheCadence) {
    std::mt19937 random(3);
    MixedPhone phone({direct(1, 100ms)});
    phone.answer = [&](int) {
        return MixedPhone::Answer{Millis{std::uniform_int_distribution(1, 90)(random)},
                                  DirectResult::Clicked};
    };
    phone.runUntil(100'000);
    CHECK_EQ(phone.taps.size(), 1000u);
    CHECK_EQ(msOf(phone.taps.back().start), 99'900);
    CHECK_EQ(phone.gestures, 0);  // Aucun doigt simulé.
}

TEST(aSlowAppGetsNoBurst) {
    MixedPhone phone({direct(1, 100ms)});
    phone.answer = [](int) { return MixedPhone::Answer{250ms, DirectResult::Clicked}; };
    phone.runUntil(10'000);
    const auto taps = phone.of(1);
    CHECK(taps.size() >= 39 && taps.size() <= 40);
    for (std::size_t i = 1; i < taps.size(); ++i) CHECK(taps[i].start - taps[i - 1].start >= 250ms);
    phone.answer = [](int) { return MixedPhone::Answer{1ms, DirectResult::Clicked}; };
    phone.runUntil(12'000);
    CHECK(phone.count(1) <= 61);  // L'appli va de nouveau vite : rien n'est rattrapé.
}

TEST(directClicksShareNothing) {
    ClickPlan plan;
    for (int id = 1; id <= 30; ++id) plan.push_back(direct(id, 1000ms));
    plan.push_back(cursor(31, 1h, 30s));
    MixedPhone phone(plan);
    phone.runUntil(30'000);
    CHECK_EQ(phone.gestures, 1);
    for (int id = 1; id <= 30; ++id) {
        const auto taps = phone.of(id);
        CHECK_EQ(taps.size(), 30u);
        for (std::size_t i = 0; i < taps.size(); ++i) {
            CHECK_EQ(msOf(taps[i].start), static_cast<std::int64_t>(i) * 1000);  // Tous à l'heure.
        }
    }
}

TEST(aCancelledGestureDoesNotTouchDirectClicks) {
    MixedPhone phone({cursor(1, 1h, 10s, 1), direct(2, 300ms, 20)});
    phone.cancel = [&](Millis) {
        return phone.gestures < 5 ? std::optional<Millis>{700ms} : std::nullopt;
    };
    phone.runUntil(60'000);
    CHECK(phone.finished());
    CHECK_EQ(phone.count(1), 1);
    const auto taps = phone.of(2);
    CHECK_EQ(taps.size(), 20u);
    for (std::size_t i = 0; i < taps.size(); ++i) {
        CHECK_EQ(msOf(taps[i].start), static_cast<std::int64_t>(i) * 300);
    }
}

TEST(withoutAButtonTheFingerTakesOver) {
    MixedPhone phone({direct(1, 500ms)});
    phone.answer = [](int) { return MixedPhone::Answer{5ms, DirectResult::NothingThere}; };
    phone.runUntil(3400);
    CHECK_EQ(phone.asked.size(), 1u);
    CHECK_EQ(msOf(phone.taps.front().start), 5);  // Refait aussitôt.
    CHECK_EQ(phone.count(1), 7);                  // Puis à son rythme : 500, 1000…
    CHECK_EQ(msOf(phone.taps[1].start), 500);
    phone.answer = [](int) { return MixedPhone::Answer{5ms, DirectResult::Clicked}; };
    phone.runUntil(3900);
    CHECK_EQ(phone.asked.size(), 2u);  // Trois secondes plus tard, il retente.
    CHECK(!phone.taps.back().finger);

    // Doigts suspendus par un toucher : il retente en direct au bout des trois secondes.
    MixedPhone paused({direct(1, 500ms)});
    paused.answer = [](int) { return MixedPhone::Answer{5ms, DirectResult::NothingThere}; };
    paused.pauseFingers(20s);
    paused.runUntil(3100);
    CHECK_EQ(paused.gestures, 0);
    CHECK_EQ(paused.asked.size(), 2u);

    MixedPhone once({direct(1, 500ms, 1), follower(2, 1)});
    once.answer = [](int) { return MixedPhone::Answer{5ms, DirectResult::NothingThere}; };
    once.runUntil(5000);
    CHECK(once.finished());
    CHECK_EQ(once.count(1), 1);
    CHECK(once.taps.front().finger);
    CHECK_EQ(once.count(2), 1);
}

TEST(aSilentAppIsLeftAlone) {
    MixedPhone phone({direct(1, 100ms), directFollower(2, 1)});
    phone.answer = [](int id) {
        return MixedPhone::Answer{10ms, id == 1 ? DirectResult::NoAnswer : DirectResult::Clicked};
    };
    phone.runUntil(10'000);
    CHECK(phone.count(1) >= 9 && phone.count(1) <= 10);
    CHECK_EQ(phone.count(2), phone.count(1));  // Compté : le suiveur suit.
    CHECK_EQ(phone.gestures, 0);               // Jamais refait au doigt.
}

TEST(aLostAnswerIsNotWaitedForever) {
    MixedPhone phone({direct(1, 100ms, 2), cursor(2, 1000ms)});
    bool first = true;
    phone.answer = [&](int) {
        const Millis after = std::exchange(first, false) ? 6500ms : 3ms;
        return MixedPhone::Answer{after, DirectResult::NothingThere};
    };
    phone.runUntil(6900);
    CHECK_EQ(phone.asked.size(), 1u);
    CHECK_EQ(phone.count(1), 1);  // Peut-être fait : compté. La réponse à 6,5 s ne change rien.
    CHECK_EQ(phone.count(2), 7);  // Les autres n'ont pas attendu.
    phone.runUntil(7500);
    CHECK_EQ(phone.asked.size(), 2u);
    CHECK_EQ(msOf(phone.asked.back().second), 7001);

    MixedPhone alone({direct(1, 100ms, 1)});  // Rien d'autre pour réveiller le moteur.
    alone.answer = [](int) { return MixedPhone::Answer{20s, DirectResult::Clicked}; };
    alone.runUntil(5900);
    CHECK(!alone.finished());
    alone.runUntil(6100);
    CHECK(alone.finished());
}

TEST(anEarlyAnswerDoesNotMoveTheClick) {
    Planner p;
    p.start({direct(1, 1h, 1), directFollower(2, 1, 100ms)}, at(40));
    const auto clicks = p.planDirect(at(0));
    CHECK_EQ(clicks.size(), 1u);
    CHECK_EQ(clicks.front().delay.count(), 40);
    p.answerDirect(1, DirectResult::Clicked, at(5));
    CHECK_EQ(msOf(*p.nextDirectDue()), 140);
}

TEST(anAnswerDuringAGestureIsNotUndone) {
    CursorPlan second = directFollower(2, 1);
    Planner p;
    p.start({cursor(1, 100ms, 10ms), second}, at(0));
    p.plan(at(0));
    CHECK_EQ(p.planDirect(at(23)).size(), 1u);
    second.method = ClickMethod::Finger;
    p.update({cursor(1, 100ms, 10ms), second}, at(30));
    p.plan(at(100));  // Réveillera 2, dont la demande attend encore.
    p.answerDirect(2, DirectResult::Clicked, at(105));
    p.rollback(at(108), at(500));
    CHECK(ids(p.plan(at(500))) == (std::vector<int>{1, 2}));
}

TEST(aLongPressNeedsAFinger) {
    CursorPlan hold = direct(1, 1000ms);
    hold.press = 101ms;
    CursorPlan tap = direct(2, 1000ms);
    tap.press = 100ms;
    MixedPhone phone({hold, tap});
    phone.runUntil(5000);
    for (const auto& t : phone.of(1)) CHECK(t.finger && t.end - t.start == 101ms);
    for (const auto& t : phone.of(2)) CHECK(!t.finger);
    CHECK_EQ(phone.count(1), 5);
    CHECK_EQ(phone.count(2), 5);
}

TEST(aDirectCursorFollowsAFinger) {
    // Tous les clics du geste comptent, pas seulement le premier : un appui long en prévoit dix.
    MixedPhone phone({cursor(1, 1h, 5s), cursor(2, 500ms, 10ms), directFollower(3, 2, 20ms)});
    phone.runUntil(4900);
    CHECK_EQ(phone.gestures, 1);
    CHECK_EQ(phone.count(3), 10);
    CHECK_EQ(msOf(phone.of(3)[1].start), 500 + 10 + kOverhead.count() + 20);

    // Interrompu avant l'appui de 1000 : celui-là ne réveille personne.
    MixedPhone touched({cursor(1, 1h, 5s), cursor(2, 500ms, 10ms), directFollower(3, 2)});
    touched.cancel = [&](Millis) { return std::optional<Millis>{900ms}; };
    touched.runUntil(1290);
    CHECK_EQ(touched.count(3), 2);
}

TEST(directClicksBeforeAnother) {
    for (const bool firstDirect : {false, true}) {
        for (const bool thenDirect : {false, true}) {
            CursorPlan then = cursor(1, 200ms, 5ms);
            CursorPlan first = preceding(2, 1, 40ms);
            if (thenDirect) then.method = ClickMethod::Direct;
            if (firstDirect) first.method = ClickMethod::Direct;
            MixedPhone phone({then, first});
            while (phone.now < at(2000) && phone.step(at(2000))) {}
            const auto a = phone.of(2);
            const auto b = phone.of(1);
            CHECK(b.size() >= 9 && a.size() >= b.size() && a.size() <= b.size() + 1);
            for (std::size_t i = 0; i < b.size(); ++i) {
                CHECK(a[i].end + 40ms <= b[i].start && b[i].start - a[i].end < 120ms);
            }
        }
    }
}

TEST(aFingerFollowsADirectCursor) {
    MixedPhone phone({direct(1, 200ms), follower(2, 1, 30ms), directFollower(3, 2)});
    phone.runUntil(10'000);
    CHECK_EQ(phone.count(1), 50);
    CHECK_EQ(phone.count(2), 50);
    CHECK_EQ(phone.count(3), 50);
    for (const auto& t : phone.of(2)) CHECK(t.finger);
}

TEST(whatHappensDuringAGestureSurvivesItsCancellation) {
    // 2 clique pendant l'appui long ; son suiveur au doigt n'a pas pu partir avant l'annulation.
    MixedPhone phone({cursor(1, 1h, 10s, 1), direct(2, 1h, 1), follower(3, 2)});
    phone.cancel = [&](Millis) {
        return phone.gestures == 1 ? std::optional<Millis>{800ms} : std::nullopt;
    };
    phone.runUntil(60'000);
    CHECK(phone.finished());
    CHECK_EQ(phone.count(2), 1);
    CHECK_EQ(phone.count(3), 1);

    // Le suiveur était déjà passé dans ce geste, puis a été réveillé de nouveau : deux clics.
    MixedPhone again({direct(2, 400ms, 2), follower(3, 2), cursor(1, 1h, 10s, 1)});
    again.pauseFingers(20ms);
    again.cancel = [&](Millis) {
        return again.gestures == 1 ? std::optional<Millis>{800ms} : std::nullopt;
    };
    again.runUntil(60'000);
    CHECK(again.finished());
    CHECK_EQ(again.count(3), 2);
}

TEST(aCaptureDuringADirectClickProvesNothing) {
    MixedPhone phone({onColor(direct(1, 50ms), ScreenRule::Is, true)});
    phone.answer = [](int) { return MixedPhone::Answer{40ms, DirectResult::Clicked}; };
    phone.capture(1, kRed, at(0));
    phone.runUntil(100);
    CHECK_EQ(phone.count(1), 1);
    phone.capture(1, kRed, at(30));  // Demandée avant la réponse, à 40.
    phone.runUntil(200);
    CHECK_EQ(phone.count(1), 1);
    phone.capture(1, kRed, at(150));
    phone.runUntil(300);
    CHECK_EQ(phone.count(1), 2);
}

TEST(answersFromBeforeARestartDoNotCount) {
    MixedPhone phone({direct(1, 1h, 1)});
    phone.answer = [](int) { return MixedPhone::Answer{800ms, DirectResult::Clicked}; };
    phone.runUntil(300);
    phone.restart({direct(1, 1h, 1), direct(2, 1h, 1)});
    phone.runUntil(700);
    CHECK_EQ(phone.asked.size(), 2u);  // 2 part tout de suite ; 1 attend l'ancienne réponse.
    phone.runUntil(850);
    CHECK(!phone.finished());
    CHECK_EQ(phone.asked.size(), 3u);
    phone.runUntil(2000);
    CHECK(phone.finished());

    // Si l'ancienne réponse ne vient jamais, il n'attend pas plus de six secondes.
    MixedPhone lost({direct(1, 1h, 1)});
    lost.answer = [](int) { return MixedPhone::Answer{9s, DirectResult::Clicked}; };
    lost.runUntil(300);
    lost.restart({direct(1, 1h, 1)});
    lost.runUntil(6100);
    CHECK_EQ(lost.asked.size(), 2u);
    CHECK_EQ(msOf(lost.asked.back().second), 6000);

    // Pareil pour un curseur retiré puis remis.
    phone.restart({direct(1, 1h, 1)});
    phone.runUntil(2100);
    phone.update({cursor(3, 1h)});
    phone.runUntil(2200);
    phone.update({direct(1, 1h, 1), cursor(3, 1h)});
    phone.runUntil(2810);
    CHECK_EQ(phone.count(1), 0);
    phone.runUntil(4000);
    CHECK_EQ(phone.count(1), 1);
}

TEST(changingTheMethodWhileRunning) {
    MixedPhone phone({direct(1, 100ms, 30)});
    phone.answer = [](int) { return MixedPhone::Answer{30ms, DirectResult::Clicked}; };
    phone.runUntil(910);  // Une demande est en attente de réponse.
    phone.update({cursor(1, 100ms, 0ms, 30)});
    phone.runUntil(2010);
    CHECK(phone.taps.back().finger);
    phone.update({direct(1, 100ms, 30)});
    phone.runUntil(10'000);
    CHECK(!phone.taps.back().finger);
    CHECK_EQ(phone.count(1), 30);
    CHECK(phone.finished());

    // Déplacé, il retente le bouton sans attendre les trois secondes.
    MixedPhone moved({direct(1, 100ms)});
    moved.answer = [](int) { return MixedPhone::Answer{1ms, DirectResult::NothingThere}; };
    moved.runUntil(500);
    CHECK_EQ(moved.asked.size(), 1u);
    CursorPlan elsewhere = direct(1, 100ms);
    elsewhere.at.x += 100;
    moved.update({elsewhere});
    moved.forgetFallback(1);
    moved.runUntil(700);
    CHECK_EQ(moved.asked.size(), 2u);
}

TEST(switchingToDirectDuringItsLastPress) {
    // 1 a 19 appuis dans le geste, le dernier de 900 à 949 ; il passe en direct à 910, et
    // l'utilisateur touche l'écran à 920. L'appui interrompu ne doit pas être compté.
    const CursorPlan hold = cursor(2, 1h, 5s, 1);
    const CursorPlan ticker = direct(3, 305ms, 4);  // Fait réexaminer les clics directs à 915.
    CursorPlan switched = cursor(1, 50ms, 49ms, 20);
    MixedPhone phone({hold, switched, ticker});
    phone.cancel = [&](Millis) {
        return phone.gestures == 1 ? std::optional<Millis>{920ms} : std::nullopt;
    };
    phone.runUntil(910);
    switched.method = ClickMethod::Direct;
    phone.update({hold, switched, ticker});
    phone.runUntil(60'000);
    CHECK(phone.finished());
    CHECK_EQ(phone.count(1), 20);
}

TEST(briefGesturesGiveTheScreenBack) {
    ClickPlan plan{cursor(1, 2000ms, 700ms), cursor(2, 50ms, 100ms)};
    for (int id = 3; id <= 8; ++id) plan.push_back(cursor(id, 400ms, 40ms));
    MixedPhone phone(plan);
    phone.brief(true);  // La durée de chaque geste est vérifiée par MixedPhone.
    phone.runUntil(60'000);
    for (const CursorPlan& c : plan) CHECK(phone.count(c.id) >= 20);  // Personne n'est oublié.
    const int brief = phone.gestures;
    phone.brief(false);
    phone.runUntil(120'000);
    CHECK(phone.gestures - brief < brief);
}

// ---- Doigts et clics directs mélangés au hasard ----

namespace {

class MixedChaos {
public:
    explicit MixedChaos(std::uint32_t seed, bool limited)
        : random_(seed), limited_(limited),
          phone_(randomPlan(), chance(50) ? kOldMaxStrokes : kMaxStrokes, seed) {
        phone_.answer = [this](int) { return randomAnswer(); };
        phone_.cancel = [this](Millis length) {
            return chance(20) ? std::optional<Millis>{pick(0, static_cast<int>(length.count()))}
                              : std::nullopt;
        };
        phone_.brief(chance(30));
    }

    MixedPhone& phone() { return phone_; }

    // Réglages, touchers, captures et redémarrages, au milieu de tout.
    void disturb() {
        if (chance(3)) phone_.pauseFingers(Millis{pick(1, 3000)});
        if (limited_) return;
        for (const CursorPlan& c : phone_.plan()) {
            if (c.watch.rule == ScreenRule::Off || !chance(20)) continue;
            phone_.capture(c.id, chance(70) ? kRed : kBlue, phone_.now - Millis{pick(0, 60)});
        }
        if (chance(2)) phone_.update(changed(phone_.plan()));
        if (chance(1)) phone_.restart(randomPlan());
        if (chance(1)) phone_.brief(chance(50));
    }

private:
    int pick(int lo, int hi) { return std::uniform_int_distribution(lo, hi)(random_); }
    bool chance(int percent) { return pick(1, 100) <= percent; }

    MixedPhone::Answer randomAnswer() {
        const int dice = pick(1, 100);
        const auto result = dice <= 75   ? DirectResult::Clicked
                            : dice <= 90 ? DirectResult::NothingThere
                                         : DirectResult::NoAnswer;
        return {Millis{chance(97) ? pick(0, 80) : pick(4000, 9000)}, result};
    }

    CursorPlan randomCursor(int id) {
        CursorPlan c = cursor(id, Millis{chance(20) ? 0 : pick(1, 900)},
                              Millis{chance(70) ? pick(0, 100) : pick(101, 4000)});
        if (chance(60)) c.method = ClickMethod::Direct;
        if (chance(30)) c.intervalUpTo = c.interval + Millis{pick(1, 500)};
        if (limited_ || chance(30)) c.limit = pick(1, 25);
        if (chance(35)) {
            // Sans boucle quand le plan doit se terminer.
            (chance(60) ? c.after : c.before) = limited_ ? pick(0, id - 1) : pick(1, 9);
            c.linkDelay = Millis{chance(40) ? 0 : pick(1, 700)};
            if (chance(30)) c.linkDelayUpTo = c.linkDelay + Millis{pick(1, 500)};
        }
        if (!limited_ && chance(25)) {
            c = onColor(c, chance(50) ? ScreenRule::Is : ScreenRule::IsNot, chance(50));
        }
        return c;
    }
    ClickPlan randomPlan() {
        ClickPlan plan;
        const int count = pick(1, 8);
        for (int id = 1; id <= count; ++id) plan.push_back(randomCursor(id));
        std::shuffle(plan.begin(), plan.end(), random_);
        return plan;
    }
    ClickPlan changed(ClickPlan plan) {
        for (CursorPlan& c : plan) {
            if (chance(30)) c = randomCursor(c.id);
        }
        if (plan.size() > 1 && chance(40)) plan.pop_back();
        const int added = pick(1, 9);
        const bool known = std::any_of(plan.begin(), plan.end(),
                                       [&](const CursorPlan& c) { return c.id == added; });
        if (!known) plan.push_back(randomCursor(added));
        return plan;
    }

    std::mt19937 random_;
    bool limited_;
    MixedPhone phone_;
};

}  // namespace

TEST(mixedPlansKeepTheRules) {
    std::size_t fingers = 0;
    std::size_t directs = 0;
    for (std::uint32_t seed = 1; seed <= 1500; ++seed) {
        const int before = testing::failures();
        MixedChaos chaos(seed, false);
        for (int i = 0; i < 300 && chaos.phone().step(Time::max()); ++i) chaos.disturb();
        for (const auto& t : chaos.phone().taps) ++(t.finger ? fingers : directs);
        if (testing::failures() != before) {
            std::printf("  graine %u\n", seed);
            break;
        }
    }
    std::printf("melange au hasard : %zu doigts, %zu clics directs verifies\n", fingers, directs);
    CHECK(fingers > 10'000 && directs > 10'000);
}

TEST(mixedLimitsStayExact) {
    for (std::uint32_t seed = 1; seed <= 600; ++seed) {
        MixedChaos chaos(seed, true);
        MixedPhone& phone = chaos.phone();
        for (int i = 0; i < 20'000 && phone.step(Time::max()); ++i) chaos.disturb();
        bool exact = phone.finished();
        for (const CursorPlan& c : phone.plan()) {
            const auto done = phone.count(c.id);
            const bool linked = c.after != 0 || c.before != 0;
            exact = exact && (linked ? done >= 1 && done <= c.limit : done == c.limit);
        }
        CHECK(exact);
        if (!exact) {
            std::printf("  graine %u\n", seed);
            break;
        }
    }
}

// ==== ClickEngine : avec le vrai thread ====

namespace {

// Un faux Android : note les gestes et y répond selon `mode`.
class Bench {
public:
    enum class Mode { Complete, Cancel, Refuse, Silent };

    std::atomic<Mode> mode{Mode::Complete};
    std::atomic<int> stops{0};
    // Réponse aux clics directs ; négatif = silence.
    std::atomic<int> directReply{static_cast<int>(DirectResult::Clicked)};
    std::atomic<bool> realistic{false};  // Le geste dure ce qu'il durerait sur un téléphone.

    explicit Bench(std::size_t maxStrokes = kMaxStrokes)
        : engine_([this](const Gesture& g) { return dispatch(g); },
                  [this](const DirectClick& c) { direct(c); }, [this] { ++stops; }, maxStrokes) {
        self_ = &engine_;
    }

    ClickEngine& engine() { return engine_; }

    struct Sent {
        Gesture gesture;
        ClickEngine::Clock::time_point when;
    };
    std::vector<Sent> sent() {
        std::lock_guard lock(mutex_);
        return sent_;
    }
    std::size_t gestures() { return sent().size(); }
    std::vector<DirectClick> directs() {
        std::lock_guard lock(mutex_);
        return directs_;
    }
    std::size_t directsOf(int id) {
        const auto all = directs();
        return static_cast<std::size_t>(std::count_if(
            all.begin(), all.end(), [id](const DirectClick& c) { return c.cursorId == id; }));
    }
    std::size_t clicks() {
        std::size_t sum = 0;
        for (const Sent& s : sent()) sum += s.gesture.strokes.size();
        return sum;
    }
    // Attend une condition, sans dépendre de la charge du PC.
    template <class Condition>
    bool eventually(Condition condition, std::chrono::milliseconds limit = 3000ms) {
        const auto end = ClickEngine::Clock::now() + limit;
        while (!condition()) {
            if (ClickEngine::Clock::now() > end) return false;
            std::this_thread::sleep_for(2ms);
        }
        return true;
    }

private:
    void direct(const DirectClick& click) {
        {
            std::lock_guard lock(mutex_);
            directs_.push_back(click);
        }
        const int reply = directReply;
        if (reply >= 0) {
            self_.load()->onDirectFinished(click.cursorId, static_cast<DirectResult>(reply));
        }
    }
    bool dispatch(const Gesture& gesture) {
        {
            std::lock_guard lock(mutex_);
            sent_.push_back({gesture, ClickEngine::Clock::now()});
        }
        if (realistic) std::this_thread::sleep_for(gesture.length() + kOverhead);
        const Mode now = mode;
        if (now == Mode::Refuse) return false;
        if (now != Mode::Silent) self_.load()->onGestureFinished(gesture.id, now == Mode::Complete);
        return true;
    }

    std::mutex mutex_;
    std::vector<Sent> sent_;
    std::vector<DirectClick> directs_;
    std::atomic<ClickEngine*> self_{nullptr};
    ClickEngine engine_;  // Dernier membre : son thread utilise les autres.
};

double msBetween(ClickEngine::Clock::time_point a, ClickEngine::Clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}

}  // namespace

TEST(engineStartsThenStops) {
    Bench b;
    CHECK(!b.engine().running());
    const auto asked = ClickEngine::Clock::now();
    b.engine().start({cursor(1, 50ms), cursor(2, 50ms, 5ms)});
    CHECK(b.engine().running());
    std::this_thread::sleep_for(1000ms);
    b.engine().stop();
    CHECK(!b.engine().running());
    std::this_thread::sleep_for(30ms);
    const auto sent = b.sent();
    CHECK(!sent.empty());
    if (sent.empty()) return;
    CHECK(msBetween(asked, sent.front().when) >= 250);
    // Le dernier geste peut contenir deux clics de chaque : on mesure entre les premiers.
    const std::size_t before = b.clicks() - sent.back().gesture.strokes.size();
    const double average =
        2 * msBetween(sent.front().when, sent.back().when) / static_cast<double>(before);
    std::printf("50 ms demandees, %.1f ms mesurees sur %zu clics\n", average, before);
    CHECK(average > 45 && average < 58);  // Large : le PC peut être chargé.
    std::this_thread::sleep_for(200ms);
    CHECK_EQ(b.gestures(), sent.size());
    CHECK_EQ(b.stops.load(), 0);  // Arrêt demandé : pas de rappel.
}

TEST(engineWaitsForEachReply) {
    Bench b;
    b.mode = Bench::Mode::Silent;
    b.engine().start({cursor(1, 20ms)});
    CHECK(b.eventually([&] { return b.gestures() == 1; }));
    b.engine().onGestureFinished(999, true);  // Réponse d'un autre geste : ignorée.
    std::this_thread::sleep_for(200ms);
    CHECK_EQ(b.gestures(), 1u);
    b.engine().onGestureFinished(b.sent().back().gesture.id, true);
    CHECK(b.eventually([&] { return b.gestures() == 2; }));
}

TEST(engineRetriesWithoutReply) {
    Bench b;
    b.mode = Bench::Mode::Silent;
    b.engine().start({cursor(1, 1h, 0ms, 1)});
    CHECK(b.eventually([&] { return b.gestures() == 2; }));
    const auto sent = b.sent();
    CHECK(msBetween(sent[0].when, sent[1].when) >= 1040);
    b.engine().onGestureFinished(sent[0].gesture.id, true);  // Trop tard pour compter.
    std::this_thread::sleep_for(50ms);
    CHECK(b.engine().running());
    b.engine().onGestureFinished(sent[1].gesture.id, true);
    CHECK(b.eventually([&] { return b.stops == 1; }));
    CHECK(!b.engine().running());
}

TEST(engineYieldsToTheFinger) {
    Bench b;
    b.engine().start({cursor(1, 20ms)});
    CHECK(b.eventually([&] { return b.gestures() >= 3; }));
    b.engine().setHeld(true);
    std::this_thread::sleep_for(30ms);
    const auto held = b.gestures();
    std::this_thread::sleep_for(150ms);
    CHECK_EQ(b.gestures(), held);

    b.mode = Bench::Mode::Cancel;
    const auto released = ClickEngine::Clock::now();
    b.engine().setHeld(false);
    b.engine().update({cursor(1, 0ms)});  // N'écourte pas la pause.
    CHECK(b.eventually([&] { return b.gestures() == held + 2; }));
    const auto sent = b.sent();
    CHECK(msBetween(released, sent[held].when) >= 150);
    CHECK(msBetween(sent[held].when, sent[held + 1].when) >= 400);
    b.engine().stop();
}

TEST(engineReplaysACancelledGesture) {
    Bench b;
    b.mode = Bench::Mode::Cancel;
    b.engine().start({cursor(1, 1h, 500ms, 1), cursor(2, 1h, 500ms, 1)});
    CHECK(b.eventually([&] { return b.gestures() == 1; }));
    b.mode = Bench::Mode::Complete;
    CHECK(b.eventually([&] { return b.stops == 1; }));
    const auto sent = b.sent();
    CHECK_EQ(sent.size(), 2u);
    CHECK_EQ(sent.back().gesture.strokes.size(), 2u);
    CHECK(sent.back().gesture.id != sent.front().gesture.id);
}

TEST(engineCountsWhatWasDoneBeforeTheTouch) {
    Bench b;
    b.mode = Bench::Mode::Silent;
    b.engine().start({cursor(1, 1h, 30s, 1), cursor(2, 100ms, 5ms, 10)});
    CHECK(b.eventually([&] { return b.gestures() == 1; }));
    std::this_thread::sleep_for(350ms);
    b.mode = Bench::Mode::Complete;
    const auto first = b.sent().front();
    const auto finishedAfter = [](double ms) { return static_cast<int>((ms + 95) / 100); };
    const int least = finishedAfter(msBetween(first.when, ClickEngine::Clock::now()));
    b.engine().onGestureFinished(first.gesture.id, false);
    const int most = finishedAfter(msBetween(first.when, ClickEngine::Clock::now()) + 50);
    CHECK(b.eventually([&] { return b.stops == 1; }));
    CHECK_EQ(b.gestures(), 2u);
    const auto done = 10 - countOf(b.sent().back().gesture.strokes, 2);
    CHECK(done >= std::min(least, 10) && done <= most);
    CHECK_EQ(countOf(b.sent().back().gesture.strokes, 1), 1);
}

TEST(engineGivesUpWhenRefused) {
    Bench b;
    b.mode = Bench::Mode::Refuse;
    b.engine().start({cursor(1, 20ms)});
    CHECK(b.eventually([&] { return b.stops == 1; }));
    CHECK(!b.engine().running());
    CHECK_EQ(b.gestures(), 10u);
    b.mode = Bench::Mode::Complete;  // Un nouveau départ repart de zéro.
    b.engine().start({cursor(1, 20ms)});
    CHECK(b.eventually([&] { return b.gestures() > 12; }));
}

TEST(stoppingDuringTheLastRefusalStaysSilent) {
    std::atomic<ClickEngine*> self{nullptr};
    std::atomic<int> calls{0};
    std::atomic<int> stops{0};
    ClickEngine engine(
        [&](const Gesture&) {
            if (++calls == 10) self.load()->stop();
            return false;
        },
        [](const DirectClick&) {}, [&] { ++stops; });
    self = &engine;
    engine.start({cursor(1, 20ms)});
    for (int i = 0; i < 300 && calls < 10; ++i) std::this_thread::sleep_for(10ms);
    std::this_thread::sleep_for(50ms);
    CHECK_EQ(calls.load(), 10);
    CHECK_EQ(stops.load(), 0);  // L'utilisateur a déjà arrêté : rien à lui annoncer.
}

TEST(engineRunsFlatOutAtZero) {
    Bench b;
    b.realistic = true;
    b.engine().start({cursor(1, 0ms), cursor(2, 0ms)});
    std::this_thread::sleep_for(750ms);
    b.engine().stop();
    std::printf("0 ms, deux curseurs : %zu clics en 0,5 s\n", b.clicks());
    CHECK(b.clicks() > 90);
    checkGesture(b.sent().front().gesture.strokes);
    CHECK_EQ(b.sent().front().gesture.strokes.size(), 20u);
}

TEST(engineHonoursTheStrokeLimit) {
    Bench b(kOldMaxStrokes);
    b.engine().start({cursor(1, 0ms, 0ms, 15)});
    CHECK(b.eventually([&] { return b.stops == 1; }));
    const auto sent = b.sent();
    CHECK_EQ(sent.size(), 2u);
    CHECK_EQ(sent.front().gesture.strokes.size(), 10u);
    CHECK_EQ(sent.back().gesture.strokes.size(), 5u);
}

TEST(engineStopsByItselfAtTheLimit) {
    Bench b;
    b.engine().start({cursor(1, 10ms, 5ms, 7), cursor(2, 30ms, 5ms, 2)});
    CHECK(b.eventually([&] { return b.stops == 1; }));
    CHECK(!b.engine().running());
    CHECK_EQ(b.clicks(), 9u);
    b.engine().start({});  // Rien à faire : s'arrête aussitôt, au lieu d'attendre pour rien.
    CHECK(b.eventually([&] { return b.stops == 2; }));
    CHECK_EQ(b.clicks(), 9u);
}

TEST(engineSleepsForHoursAndWakes) {
    Bench b;
    b.engine().start({cursor(1, 999'999h)});
    CHECK(b.eventually([&] { return b.gestures() == 1; }));
    std::this_thread::sleep_for(150ms);
    CHECK_EQ(b.gestures(), 1u);
    CHECK(b.engine().running());
    b.engine().update({cursor(1, 20ms)});
    CHECK(b.eventually([&] { return b.gestures() > 4; }, 1000ms));
}

TEST(engineWakesOnColor) {
    Bench b;
    b.engine().start({onColor(cursor(1, 10ms), ScreenRule::Is, true)});
    std::this_thread::sleep_for(400ms);
    CHECK_EQ(b.gestures(), 0u);
    CHECK(b.engine().running());
    b.engine().setSamples({{1, kBlue}}, ClickEngine::Clock::now());
    std::this_thread::sleep_for(50ms);
    CHECK_EQ(b.gestures(), 0u);
    b.engine().setSamples({{1, kRed}}, ClickEngine::Clock::now());
    CHECK(b.eventually([&] { return b.gestures() == 1; }, 500ms));
    std::this_thread::sleep_for(100ms);
    CHECK_EQ(b.clicks(), 1u);  // Un seul appui par relevé.
}

TEST(aRestartForgetsTheGestureInFlight) {
    Bench b;
    b.mode = Bench::Mode::Silent;
    b.engine().start({cursor(1, 1h, 60s, 1)});
    CHECK(b.eventually([&] { return b.gestures() == 1; }));
    b.engine().stop();
    b.engine().start({cursor(2, 1h, 5ms, 1)});
    // Le nouveau départ n'attend pas la fin de l'appui de 60 s.
    CHECK(b.eventually([&] { return b.gestures() == 2; }, 1500ms));
    const auto sent = b.sent();
    CHECK_EQ(sent.back().gesture.strokes.front().cursorId, 2);
    b.engine().onGestureFinished(sent.front().gesture.id, true);  // Ne compte pas pour lui.
    std::this_thread::sleep_for(50ms);
    CHECK_EQ(b.stops.load(), 0);
    b.engine().onGestureFinished(sent.back().gesture.id, true);
    CHECK(b.eventually([&] { return b.stops == 1; }, 500ms));
}

TEST(engineNeedsNoGestureForDirectClicks) {
    Bench b;
    b.mode = Bench::Mode::Refuse;  // Personne ne devrait s'en apercevoir.
    b.engine().start({direct(1, 20ms, 10), direct(2, 0ms, 50)});
    CHECK(b.eventually([&] { return b.stops == 1; }));
    CHECK_EQ(b.gestures(), 0u);
    CHECK_EQ(b.directsOf(1), 10u);
    CHECK_EQ(b.directsOf(2), 50u);
}

TEST(engineClicksDirectlyDuringAGesture) {
    Bench b;
    b.mode = Bench::Mode::Silent;
    b.engine().start({cursor(1, 1h, 30s, 1), direct(2, 20ms)});
    CHECK(b.eventually([&] { return b.gestures() == 1 && b.directsOf(2) >= 10; }));
    b.engine().onGestureFinished(b.sent().front().gesture.id, false);
    const auto before = b.directsOf(2);
    // Même pendant la pause qui suit l'annulation.
    CHECK(b.eventually([&] { return b.directsOf(2) >= before + 5; }, 350ms));
    b.engine().setHeld(true);  // Mais plus rien pendant que l'utilisateur touche Helix.
    std::this_thread::sleep_for(30ms);
    const auto held = b.directsOf(2);
    std::this_thread::sleep_for(100ms);
    b.engine().setSamples({}, ClickEngine::Clock::now());  // Réveille le moteur, sans plus.
    std::this_thread::sleep_for(20ms);
    CHECK_EQ(b.directsOf(2), held);
    const auto released = ClickEngine::Clock::now();
    b.engine().setHeld(false);
    CHECK(b.eventually([&] { return b.directsOf(2) > held; }));
    CHECK(msBetween(released, ClickEngine::Clock::now()) >= 149);
}

TEST(engineFallsBackToTheFinger) {
    Bench b;
    b.directReply = static_cast<int>(DirectResult::NothingThere);
    b.engine().start({direct(1, 1h, 1)});
    CHECK(b.eventually([&] { return b.stops == 1; }));
    CHECK_EQ(b.directsOf(1), 1u);
    CHECK_EQ(b.gestures(), 1u);
}

TEST(engineWaitsForADirectFollower) {
    Bench b;
    b.engine().start({cursor(1, 1h, 5ms, 1), directFollower(2, 1)});
    CHECK(b.eventually([&] { return b.stops == 1; }));
    CHECK_EQ(b.directsOf(2), 1u);
}

TEST(engineIgnoresAnswersFromBeforeAStop) {
    Bench b;
    b.directReply = -1;
    b.engine().start({direct(1, 1h, 1)});
    CHECK(b.eventually([&] { return b.directsOf(1) == 1; }));
    b.engine().stop();
    b.engine().start({direct(1, 1h, 1)});
    std::this_thread::sleep_for(50ms);
    b.engine().onDirectFinished(1, DirectResult::Clicked);
    CHECK(b.eventually([&] { return b.directsOf(1) == 2; }));
    CHECK_EQ(b.stops.load(), 0);
    b.engine().onDirectFinished(1, DirectResult::Clicked);
    CHECK(b.eventually([&] { return b.stops == 1; }));
}

TEST(engineLeavesTheScreenAfterATouch) {
    Bench b;
    b.engine().setTouchPause(300ms);
    b.engine().start({cursor(1, 20ms), direct(2, 20ms)});
    CHECK(b.eventually([&] { return b.gestures() >= 2; }, 500ms));
    b.engine().onUserTouch();
    std::this_thread::sleep_for(150ms);
    b.engine().onUserTouch();  // Relance le délai.
    const auto touched = ClickEngine::Clock::now();
    const auto before = b.gestures();
    const auto directs = b.directsOf(2);
    CHECK(b.eventually([&] { return b.gestures() > before; }));
    const auto next = b.sent()[before];
    CHECK(msBetween(touched, next.when) >= 299);
    CHECK(b.directsOf(2) >= directs + 8);  // Eux ne gênent personne.
    CHECK(next.gesture.strokes.size() <= 4);  // Rien n'est rattrapé.
}

TEST(loweringThePauseLiftsIt) {
    for (const Millis lower : {0ms, 50'000ms}) {
        Bench b;
        b.engine().setTouchPause(60s);
        b.engine().onUserTouch();  // Toucher « Démarrer » ne suspend rien.
        ClickPlan plan;
        for (int id = 1; id <= 6; ++id) plan.push_back(cursor(id, 100ms, 40ms));
        b.engine().start(plan);
        CHECK(b.eventually([&] { return b.gestures() >= 1; }));
        CHECK(b.sent().front().gesture.length() <= 150ms);
        b.mode = Bench::Mode::Cancel;  // Un geste annulé vaut un toucher.
        const auto before = b.gestures();
        CHECK(b.eventually([&] { return b.gestures() > before; }));
        std::this_thread::sleep_for(50ms);
        const auto paused = b.gestures();
        b.mode = Bench::Mode::Complete;
        std::this_thread::sleep_for(500ms);  // Bien plus que la pause habituelle.
        CHECK_EQ(b.gestures(), paused);
        b.engine().setTouchPause(lower);
        CHECK(b.eventually([&] { return b.gestures() > paused; }, 200ms));
        // Sans pause, plus besoin de gestes courts.
        CHECK_EQ(b.sent()[paused].gesture.length() <= 150ms, lower > 0ms);
    }
}

TEST(theStoppedCallbackMayRestart) {
    std::atomic<ClickEngine*> self{nullptr};
    std::atomic<int> stops{0};
    ClickEngine engine(
        [&](const Gesture& g) {
            self.load()->onGestureFinished(g.id, true);
            return true;
        },
        [](const DirectClick&) {},
        [&] {
            if (++stops == 1) self.load()->start({cursor(1, 10ms, 0ms, 1)});
        });
    self = &engine;
    engine.start({cursor(1, 10ms, 0ms, 1)});
    for (int i = 0; i < 300 && stops < 2; ++i) std::this_thread::sleep_for(10ms);
    CHECK_EQ(stops.load(), 2);
}

TEST(concurrentCallsAreSafe) {
    auto b = std::make_unique<Bench>();
    ClickEngine& engine = b->engine();
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&engine, t] {
            std::mt19937 random(static_cast<std::uint32_t>(t));
            for (int i = 0; i < 1500; ++i) {
                switch (random() % 10) {
                    case 0: engine.start({cursor(1, 0ms), cursor(2, 5ms, 0ms, 3)}); break;
                    case 7:
                        engine.start({direct(1, 0ms), direct(2, 3ms, 5), follower(3, 1)});
                        break;
                    case 8: engine.onUserTouch(); break;
                    case 9: engine.setTouchPause(Millis{random() % 3}); break;
                    case 1: engine.stop(); break;
                    case 2: engine.update({cursor(2, 0ms), follower(3, 2)}); break;
                    case 3: engine.setHeld(true); break;
                    case 4: engine.setHeld(false); break;
                    case 5:
                        engine.onGestureFinished(random() % 50, random() % 2 == 0);
                        engine.onDirectFinished(static_cast<int>(random() % 4),
                                                static_cast<DirectResult>(random() % 3));
                        break;
                    default: engine.setSamples({{1, kRed}}, ClickEngine::Clock::now()); break;
                }
                if (i % 50 == 0) std::this_thread::sleep_for(1ms);
            }
        });
    }
    for (std::thread& t : threads) t.join();
    engine.stop();
    engine.setHeld(false);
    engine.setTouchPause(0ms);
    std::this_thread::sleep_for(50ms);
    const auto quiet = b->gestures();
    const int stops = b->stops;
    engine.start({cursor(1, 10ms, 0ms, 2)});  // Il marche toujours.
    CHECK(b->eventually([&] { return b->stops == stops + 1; }));
    CHECK_EQ(b->gestures(), quiet + 1);
    engine.start({cursor(1, 0ms)});
    b.reset();  // Détruit en pleine marche.
}

HELIX_TEST_MAIN()
