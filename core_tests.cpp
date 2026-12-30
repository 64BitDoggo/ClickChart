// g++ -std=c++20 -Isrc tests/core_tests.cpp -o core_tests && ./core_tests
#include "core/Chart.hpp"
#include "core/Recorder.hpp"
#include <cstdio>
#include <map>
#include <random>

using namespace core;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

// A tiny deterministic "ship": holding pushes up, releasing falls.
struct Sim {
    double y = 0, vy = 0;
    KeyState keys {};
    void apply(InputEvent const& e) { keys[keyIndex(e.button, e.player2)] = e.down; if (e.down) vy += 0.3; }
    void step() { vy += keys[0] ? 0.11 : -0.09; vy += keys[3] ? 0.013 : 0; y += vy; }
    bool operator==(Sim const&) const = default;
};

struct Snapshot { int tick; Sim sim; };

// Practice run with random clicks, deaths and checkpoints; steps per frame vary the
// way speedhack and lag vary them. The finished macro must replay to the same state.
static void practiceRoundTrip(unsigned seed, double speed) {
    std::mt19937 rng(seed);
    auto chance = [&](int n) { return static_cast<int>(rng() % n) == 0; };
    Macro macro;
    Recorder rec(macro);
    Sim sim;
    std::vector<Snapshot> checkpoints;
    std::vector<Sim> trace(1, sim);
    KeyState finger {};
    int tick = 0;
    double carry = 0;
    int deaths = 0;
    const int end = 6000;
    rec.restart();

    while (tick < end) {
        // Input arrives once per rendered frame.
        for (int key : {0, 3}) if (chance(4)) {
            finger[key] = !finger[key];
            rec.input(keyButton(key), keyPlayer2(key), finger[key]);
        }
        carry += 240.0 / 60.0 * speed;
        while (carry >= 1 && tick < end) {
            rec.step(tick, [&](InputEvent const& e) { sim.apply(e); });
            sim.step();
            ++tick; carry -= 1;
            trace.resize(tick); trace.push_back(sim);
        }
        if (chance(40)) checkpoints.push_back({tick, sim});
        if (deaths < 60 && chance(50)) {
            ++deaths;
            if (chance(2)) { finger[0] = !finger[0]; rec.trackOnly(Jump, false, finger[0]); }
            if (checkpoints.empty()) { sim = {}; tick = 0; rec.restart(); }
            else {
                if (checkpoints.size() > 1 && chance(4)) checkpoints.pop_back();
                sim = checkpoints.back().sim; tick = checkpoints.back().tick; rec.rewind(tick);
            }
            trace.resize(tick + 1);
        }
    }
    CHECK(deaths > 5);

    Player player(macro);
    Sim replay;
    bool same = true;
    KeyState held {};
    for (auto const& e : macro.events) { bool& h = held[keyIndex(e.button, e.player2)]; CHECK(h != e.down); h = e.down; }
    for (int t = 0; t < end; ++t) {
        player.step(t, [&](InputEvent const& e) { replay.apply(e); });
        replay.step();
        if (!(replay == trace[t + 1])) { same = false; break; }
    }
    CHECK(same);
}

static Macro tapes(std::vector<std::pair<int, int>> notes, int button = Jump, bool p2 = false) {
    Macro m;
    for (auto [a, b] : notes) { m.events.push_back({a, button, p2, true}); m.events.push_back({b, button, p2, false}); }
    m.sanitize();
    return m;
}

int main() {
    for (unsigned s = 0; s < 200; ++s) for (double speed : {0.1, 0.5, 1.0, 2.0}) practiceRoundTrip(s, speed);

    { // lost release and stray release
        Macro m; Recorder r(m); r.restart();
        r.input(Jump, false, false); r.input(Jump, false, true); r.step(5, [](auto&) {});
        r.input(Jump, false, true); r.step(9, [](auto&) {});
        std::vector<InputEvent> want {{5,1,false,true},{9,1,false,false},{9,1,false,true}};
        CHECK(m.events == want);
        r.input(7, false, true); r.step(10, [](auto&) {}); CHECK(m.events.size() == 3);
    }
    { // sanitize
        Macro m; m.events = {{20,1,false,false},{10,1,false,true},{10,9,false,true},{-1,1,false,true},{15,1,false,true}};
        m.sanitize(); CHECK(m.events.size() == 2 && m.events[1].tick == 20 && m.lengthTicks == 20);
    }
    { // chart shape: tap, hold, hold cut off by the level end, lane order
        auto m = tapes({{24, 30}, {240, 480}});
        m.events.push_back({600, Jump, false, true});
        m.events.push_back({610, Right, false, true}); m.events.push_back({612, Left, true, true});
        m.lengthTicks = 720;
        auto c = Chart::fromMacro(m, 120);
        CHECK(c.lanes.size() == 3 && c.noteCount() == 5);
        CHECK(c.lanes[0].key == 0 && c.lanes[1].key == 2 && c.lanes[2].key == 4);
        auto& n = c.lanes[0].notes;
        CHECK(!n[0].hold && n[0].startMs == 100); CHECK(n[1].hold && n[1].endMs == 2000); CHECK(n[2].endMs == 3000);
        CHECK(c.laneFor(4) == 2 && c.laneFor(3) == -1);
        CHECK(Chart::fromMacro(tapes({{1, 2}}), 120).laneFor(3) == 0);
        CHECK(Chart::fromMacro({}, 120).lanes.empty());
    }
    { // judging
        Judge j; j.load(Chart::fromMacro(tapes({{240, 246}, {480, 960}, {1200, 1206}, {1440, 1680}}), 120), {});
        CHECK(j.press(0, 500).judgement == Judgement::None);
        CHECK(j.press(0, 1020).judgement == Judgement::Perfect); CHECK(!j.release(0, 1040));
        auto g = j.press(0, 1950); CHECK(g.judgement == Judgement::Great && g.offsetMs == -50);
        CHECK(!j.release(0, 3950));
        CHECK(j.score().combo == 2);
        CHECK(j.update(5200) == 1); CHECK(j.score().combo == 0 && j.score().miss == 1);
        CHECK(j.press(0, 6000).judgement == Judgement::Perfect); CHECK(j.release(0, 6300)); CHECK(j.score().dropped == 1);
        CHECK(std::abs(j.score().accuracy() - (1 + .75 + 1 - .25) * 25) < 1e-9);
        j.rewind(3000); CHECK(j.score().judged() == 2 && j.score().dropped == 0 && j.score().maxCombo == 2);
        CHECK(j.press(0, 5000).judgement == Judgement::Perfect);
        j.rewind(0); CHECK(j.score().judged() == 0 && j.score().maxCombo == 0);
    }
    { // 15 CPS spam, slightly late, one click skipped: only that note is missed
        std::vector<std::pair<int, int>> spam; for (int i = 0; i < 100; ++i) spam.push_back({240 + i * 16, 248 + i * 16});
        Judge j; j.load(Chart::fromMacro(tapes(spam), 120), {});
        for (int i = 0; i < 100; ++i) { double t = ticksToMs(240 + i * 16) + 20; j.update(t); if (i != 50) { j.press(0, t); j.release(0, t + 30); } }
        j.update(1e9);
        CHECK(j.score().judged() == 100); CHECK(j.score().miss == 1); CHECK(j.score().perfect >= 98);
    }
    std::printf(failures ? "%d checks failed\n" : "all core tests passed\n", failures);
    return failures != 0;
}
