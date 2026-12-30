#pragma once
// Pure C++: no Geode or GD types in src/core, so tests/ can run it without the game.
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace core {

// Physics runs at 240 steps per second of level time. Everything is stored in
// steps, never in real time, which is why speedhack does not affect a macro.
inline constexpr double kTicksPerSecond = 240.0;
inline double ticksToMs(double ticks) { return ticks * 1000.0 / kTicksPerSecond; }

// GD's own button numbers.
enum Button : int { Jump = 1, Left = 2, Right = 3 };

inline constexpr int kKeyCount = 6;
inline bool validButton(int button) { return button >= Jump && button <= Right; }
inline int keyIndex(int button, bool player2) { return (button - 1) + (player2 ? 3 : 0); }
inline int keyButton(int key) { return key % 3 + 1; }
inline bool keyPlayer2(int key) { return key >= 3; }

struct InputEvent {
    int tick = 0;
    int button = Jump;
    bool player2 = false;
    bool down = false;
    bool operator==(InputEvent const&) const = default;
};

using KeyState = std::array<bool, kKeyCount>;

struct Macro {
    std::string levelName;
    int levelID = 0;
    std::uint64_t seed = 0;
    int lengthTicks = 0;
    std::vector<InputEvent> events; // sorted by tick, stable within a tick

    bool empty() const { return events.empty(); }

    void clear() {
        events.clear();
        lengthTicks = 0;
    }

    // Drops everything from `tick` onwards (used when a checkpoint is loaded).
    void truncateFrom(int tick) {
        events.resize(firstAt(tick));
        lengthTicks = std::min(lengthTicks, tick);
    }

    // Index of the first event at or after `tick`.
    std::size_t firstAt(int tick) const {
        auto it = std::lower_bound(events.begin(), events.end(), tick,
            [](InputEvent const& e, int t) { return e.tick < t; });
        return static_cast<std::size_t>(it - events.begin());
    }

    // Which keys the macro is holding after all of its events.
    KeyState heldAtEnd() const {
        KeyState held {};
        for (auto const& e : events) held[keyIndex(e.button, e.player2)] = e.down;
        return held;
    }

    // Repairs data from files: drops bad buttons, sorts, removes repeats.
    void sanitize() {
        std::erase_if(events, [](InputEvent const& e) { return !validButton(e.button) || e.tick < 0; });
        std::stable_sort(events.begin(), events.end(),
            [](InputEvent const& a, InputEvent const& b) { return a.tick < b.tick; });
        KeyState held {};
        std::erase_if(events, [&](InputEvent const& e) {
            bool& state = held[keyIndex(e.button, e.player2)];
            if (state == e.down) return true;
            state = e.down;
            return false;
        });
        if (!events.empty()) lengthTicks = std::max(lengthTicks, events.back().tick);
    }
};

} // namespace core
