#pragma once
#include "Macro.hpp"

namespace core {

// Turns raw button callbacks into clean macro events.
//
// Raw input can arrive at any point in a frame. It is queued here and applied at
// one fixed point in the physics step, the same point playback uses, so recording
// and playback always see an input in the same place.
class Recorder {
public:
    explicit Recorder(Macro& macro) : m_macro(macro) {}

    void input(int button, bool player2, bool down) {
        if (!validButton(button)) return;
        m_physical[keyIndex(button, player2)] = down;
        m_pending.push_back({0, button, player2, down});
    }

    // Input that must not be recorded (player dead, level resetting), but whose
    // key state still matters after the respawn.
    void trackOnly(int button, bool player2, bool down) {
        if (validButton(button)) m_physical[keyIndex(button, player2)] = down;
    }

    // Call once per physics step. `apply` sends each event to the game.
    template <class Apply>
    void step(int tick, Apply&& apply) {
        auto pending = std::move(m_pending);
        m_pending.clear();
        for (auto e : pending) {
            e.tick = tick;
            bool& held = m_held[keyIndex(e.button, e.player2)];
            if (e.down && held) {
                // A release got lost somewhere. Insert it so the press still counts.
                emit({tick, e.button, e.player2, false}, apply);
            }
            else if (!e.down && !held) {
                continue;
            }
            held = e.down;
            emit(e, apply);
        }
        m_macro.lengthTicks = std::max(m_macro.lengthTicks, tick);
    }

    // Full restart: throw the recording away.
    void restart() {
        m_macro.clear();
        m_held = {};
        m_pending.clear();
    }

    // Practice checkpoint loaded at `tick`: forget the failed inputs after it.
    // If the macro was holding a key there but the player no longer is, release it
    // on the next step. If the player still holds it, the hold just continues.
    void rewind(int tick) {
        m_macro.truncateFrom(tick);
        m_held = m_macro.heldAtEnd();
        m_pending.clear();
        for (int key = 0; key < kKeyCount; ++key) {
            if (m_held[key] && !m_physical[key]) {
                m_pending.push_back({0, keyButton(key), keyPlayer2(key), false});
            }
        }
    }

    KeyState const& held() const { return m_held; }

private:
    template <class Apply>
    void emit(InputEvent const& e, Apply&& apply) {
        m_macro.events.push_back(e);
        apply(e);
    }

    Macro& m_macro;
    KeyState m_held {};     // what the macro says
    KeyState m_physical {}; // what the player's fingers say
    std::vector<InputEvent> m_pending;
};

// Walks a finished macro step by step.
class Player {
public:
    explicit Player(Macro const& macro) : m_macro(macro) {}

    void seek(int tick) { m_next = m_macro.firstAt(tick); }

    template <class Apply>
    void step(int tick, Apply&& apply) {
        while (m_next < m_macro.events.size() && m_macro.events[m_next].tick <= tick) {
            apply(m_macro.events[m_next++]);
        }
    }

private:
    Macro const& m_macro;
    std::size_t m_next = 0;
};

} // namespace core
