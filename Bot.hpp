#pragma once
#include "../core/Chart.hpp"
#include "../core/Recorder.hpp"
#include <Geode/Geode.hpp>

enum class Mode { Off, Record, Playback, Interactive };

struct Settings {
    std::string side;
    float approachMs, scale, opacity, clickVolume;
    bool showStats, chartInPlayback, liveSounds, playbackSounds;
    double holdMs, offsetMs;
    core::Windows windows;

    static Settings read();
};

// Player state that a checkpoint has to bring back for a macro to stay in sync.
// GD restores position and physics itself. These are the input-related values,
// which a reset clears because it lets go of every button.
struct PlayerInputState {
    // Copy only: GD's own map type on Android cannot be moved.
    PlayerInputState() = default;
    PlayerInputState(PlayerInputState const&) = default;
    PlayerInputState& operator=(PlayerInputState const&) = default;

    gd::map<int, bool> holdingButtons;
    bool jumpBuffered = false, stateRingJump = false, wasJumpBuffered = false;
    bool stateJumpBuffered = false, statePreJump = false;
    bool holdingLeft = false, holdingRight = false, leftPressedFirst = false;
    double yVelocity = 0, platformerXVelocity = 0, lastJumpTime = 0;

    void save(PlayerObject* player);
    void restore(PlayerObject* player) const;
};

struct CheckpointState {
    int tick = -1;
    std::uint64_t seed = 0;
    PlayerInputState player1, player2;
};

class ChartOverlay;

// The one object that knows what the mod is doing right now.
class Bot {
public:
    static Bot& get();

    Mode mode() const { return m_mode; }
    bool active() const { return m_mode != Mode::Off; }
    bool replaying() const { return m_mode == Mode::Playback || m_mode == Mode::Interactive; }
    core::Macro& macro() { return m_macro; }
    core::Judge const& judge() const { return m_judge; }
    Settings const& settings() const { return m_settings; }
    int tick() const { return m_tick; }

    // The new mode starts with the next reset, so it always begins at step 0.
    // The caller restarts the level.
    void requestMode(Mode mode) { m_requested = mode; }
    void turnOff() { m_mode = Mode::Off; m_requested.reset(); }
    void setMacro(core::Macro macro);

    // Level lifecycle, called from Hooks.cpp
    void enterLevel(PlayLayer* layer);
    void leaveLevel(PlayLayer* layer);
    void beginReset();
    void checkpointLoaded(CheckpointState const* state) { m_loadedCheckpoint = state; }
    void endReset(PlayLayer* layer);
    void levelCompleted();
    CheckpointState captureCheckpoint(PlayLayer* layer) const;

    // One physics step
    void step(PlayLayer* layer);
    // Returns true if the game should also receive this input right now.
    bool handleInput(PlayLayer* layer, int button, bool player2, bool down);

    void render(PlayLayer* layer);
    void backupRecording();

private:
    void inject(PlayLayer* layer, core::InputEvent const& event);
    void liveInput(int button, bool player2, bool down);
    double nowMs() const { return core::ticksToMs(m_tick); }

    Mode m_mode = Mode::Off;
    std::optional<Mode> m_requested;
    core::Macro m_macro;
    core::Recorder m_recorder {m_macro};
    core::Player m_player {m_macro};
    core::Judge m_judge;
    Settings m_settings {};
    CheckpointState const* m_loadedCheckpoint = nullptr;
    PlayLayer* m_layer = nullptr;               // the level the two nodes below live in
    ChartOverlay* m_overlay = nullptr;          // owned by the PlayLayer
    cocos2d::CCLabelBMFont* m_status = nullptr; // owned by the PlayLayer
    int m_tick = 0;
    bool m_resetting = false;
    bool m_injecting = false;
};
