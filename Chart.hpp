#pragma once
#include "Macro.hpp"
#include <cmath>
#include <optional>

namespace core {

enum class Judgement { None, Perfect, Great, Good, Miss };

struct Windows {
    double perfect = 35;
    double great = 70;
    double good = 110;

    Judgement judge(double offset) const {
        double a = std::abs(offset);
        if (a <= perfect) return Judgement::Perfect;
        if (a <= great) return Judgement::Great;
        if (a <= good) return Judgement::Good;
        return Judgement::Miss;
    }
};

struct Note {
    double startMs = 0;
    double endMs = 0;
    bool hold = false; // long enough to be drawn and judged as a hold

    // Judging state
    Judgement judgement = Judgement::None;
    bool holding = false;
    bool dropped = false; // hold let go too early
};

struct Lane {
    int key = 0;
    std::vector<Note> notes;
};

// The rhythm-game chart: one lane per key that the macro uses, one note per click.
struct Chart {
    std::vector<Lane> lanes;

    static Chart fromMacro(Macro const& macro, double holdThresholdMs) {
        std::array<std::vector<Note>, kKeyCount> notes;
        std::array<std::optional<double>, kKeyCount> pressed;

        auto close = [&](int key, double end) {
            Note n;
            n.startMs = *pressed[key];
            n.endMs = std::max(end, n.startMs);
            n.hold = n.endMs - n.startMs >= holdThresholdMs;
            notes[key].push_back(n);
            pressed[key].reset();
        };

        for (auto const& e : macro.events) {
            int key = keyIndex(e.button, e.player2);
            double ms = ticksToMs(e.tick);
            if (pressed[key]) close(key, ms);
            if (e.down) pressed[key] = ms;
        }
        // Still held when the level ended.
        for (int key = 0; key < kKeyCount; ++key) {
            if (pressed[key]) close(key, ticksToMs(macro.lengthTicks));
        }

        Chart chart;
        // Left, Jump, Right reads more naturally on screen than GD's 1, 2, 3.
        for (int key : {1, 0, 2, 4, 3, 5}) {
            if (!notes[key].empty()) chart.lanes.push_back({key, std::move(notes[key])});
        }
        return chart;
    }

    std::size_t noteCount() const {
        std::size_t n = 0;
        for (auto const& lane : lanes) n += lane.notes.size();
        return n;
    }

    // With a single lane every key plays it, so any mouse or keyboard button works.
    int laneFor(int key) const {
        if (lanes.size() == 1) return 0;
        for (std::size_t i = 0; i < lanes.size(); ++i) {
            if (lanes[i].key == key) return static_cast<int>(i);
        }
        return -1;
    }
};

struct Score {
    int perfect = 0, great = 0, good = 0, miss = 0, dropped = 0;
    int combo = 0, maxCombo = 0;

    int judged() const { return perfect + great + good + miss; }
    double accuracy() const {
        if (judged() == 0) return 100.0;
        double points = perfect + great * 0.75 + good * 0.4 - dropped * 0.25;
        return std::max(0.0, points) * 100.0 / judged();
    }
};

struct HitResult {
    Judgement judgement = Judgement::None;
    double offsetMs = 0; // negative = early
};

// Compares live clicks with the chart.
class Judge {
public:
    void load(Chart chart, Windows windows) {
        m_chart = std::move(chart);
        m_windows = windows;
        rewind(0);
        m_score = {};
    }

    Chart const& chart() const { return m_chart; }
    Score const& score() const { return m_score; }

    HitResult press(int laneIndex, double ms) {
        if (!validLane(laneIndex)) return {};
        auto& notes = m_chart.lanes[laneIndex].notes;
        std::size_t first = m_next[laneIndex];
        if (first >= notes.size()) return {};

        // Take the oldest open note, unless it is already a poor match and a later
        // one is closer. Otherwise one missed note in a spam section would make
        // every click after it look late.
        std::size_t pick = first;
        double best = std::abs(ms - notes[first].startMs);
        if (best > m_windows.great) {
            for (std::size_t i = first + 1; i < notes.size(); ++i) {
                double d = std::abs(ms - notes[i].startMs);
                if (d >= best) break;
                best = d;
                pick = i;
            }
        }
        if (best > m_windows.good) return {}; // stray click, no penalty

        for (std::size_t i = first; i < pick; ++i) miss(notes[i]);
        Note& note = notes[pick];
        HitResult result {m_windows.judge(ms - note.startMs), ms - note.startMs};
        note.judgement = result.judgement;
        note.holding = note.hold;
        m_next[laneIndex] = pick + 1;
        count(result.judgement);
        return result;
    }

    // Returns true if this release dropped a hold too early.
    bool release(int laneIndex, double ms) {
        if (!validLane(laneIndex) || m_next[laneIndex] == 0) return false;
        Note& note = m_chart.lanes[laneIndex].notes[m_next[laneIndex] - 1];
        if (!note.holding) return false;
        note.holding = false;
        if (ms >= note.endMs - m_windows.good) return false;
        note.dropped = true;
        ++m_score.dropped;
        m_score.combo = 0;
        return true;
    }

    // Expires notes nobody hit. Returns how many were missed.
    int update(double ms) {
        int missed = 0;
        for (std::size_t l = 0; l < m_chart.lanes.size(); ++l) {
            auto& notes = m_chart.lanes[l].notes;
            while (m_next[l] < notes.size() && ms - notes[m_next[l]].startMs > m_windows.good) {
                miss(notes[m_next[l]++]);
                ++missed;
            }
            if (m_next[l] > 0) {
                Note& last = notes[m_next[l] - 1];
                if (last.holding && ms > last.endMs) last.holding = false;
            }
        }
        return missed;
    }

    // Restart, or a practice checkpoint: notes from `ms` on can be played again.
    void rewind(double ms) {
        m_next.assign(m_chart.lanes.size(), 0);
        int maxCombo = m_score.maxCombo;
        m_score = {};
        std::vector<Note const*> kept;
        for (std::size_t l = 0; l < m_chart.lanes.size(); ++l) {
            for (auto& note : m_chart.lanes[l].notes) {
                note.holding = false;
                if (note.startMs < ms) {
                    ++m_next[l];
                    kept.push_back(&note);
                }
                else {
                    note.judgement = Judgement::None;
                    note.dropped = false;
                }
            }
        }
        std::stable_sort(kept.begin(), kept.end(),
            [](Note const* a, Note const* b) { return a->startMs < b->startMs; });
        for (auto note : kept) {
            count(note->judgement);
            if (note->dropped) {
                ++m_score.dropped;
                m_score.combo = 0;
            }
        }
        if (ms > 0) m_score.maxCombo = std::max(m_score.maxCombo, maxCombo);
    }

private:
    bool validLane(int i) const { return i >= 0 && i < static_cast<int>(m_chart.lanes.size()); }

    void miss(Note& note) {
        note.judgement = Judgement::Miss;
        count(Judgement::Miss);
    }

    void count(Judgement j) {
        switch (j) {
            case Judgement::None: return;
            case Judgement::Perfect: ++m_score.perfect; break;
            case Judgement::Great: ++m_score.great; break;
            case Judgement::Good: ++m_score.good; break;
            case Judgement::Miss: ++m_score.miss; m_score.combo = 0; return;
        }
        m_score.maxCombo = std::max(m_score.maxCombo, ++m_score.combo);
    }

    Chart m_chart;
    Windows m_windows;
    Score m_score;
    std::vector<std::size_t> m_next; // first unjudged note per lane
};

} // namespace core
