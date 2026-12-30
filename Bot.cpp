#include "Bot.hpp"
#include "ChartOverlay.hpp"
#include "Clicks.hpp"
#include "Storage.hpp"
#include <Geode/utils/random.hpp>

using namespace geode::prelude;

Settings Settings::read() {
    auto mod = Mod::get();
    auto integer = [&](char const* key) { return static_cast<double>(mod->getSettingValue<int64_t>(key)); };
    auto real = [&](char const* key) { return static_cast<float>(mod->getSettingValue<double>(key)); };
    auto flag = [&](char const* key) { return mod->getSettingValue<bool>(key); };

    Settings s {};
    s.side = mod->getSettingValue<std::string>("chart-side");
    s.approachMs = static_cast<float>(integer("approach-ms"));
    s.scale = real("chart-scale");
    s.opacity = real("chart-opacity");
    s.clickVolume = real("click-volume");
    s.showStats = flag("show-stats");
    s.chartInPlayback = flag("chart-in-playback");
    s.liveSounds = flag("live-sounds");
    s.playbackSounds = flag("playback-sounds");
    s.holdMs = integer("hold-ms");
    s.offsetMs = integer("offset-ms");
    s.windows.perfect = integer("perfect-ms");
    s.windows.great = std::max(integer("great-ms"), s.windows.perfect);
    s.windows.good = std::max(integer("good-ms"), s.windows.great);
    return s;
}

void PlayerInputState::save(PlayerObject* p) {
    if (!p) return;
    holdingButtons = p->m_holdingButtons;
    jumpBuffered = p->m_jumpBuffered;
    stateRingJump = p->m_stateRingJump;
    wasJumpBuffered = p->m_wasJumpBuffered;
    stateJumpBuffered = p->m_stateJumpBuffered;
    statePreJump = p->m_stateRingJump2;
    holdingLeft = p->m_holdingLeft;
    holdingRight = p->m_holdingRight;
    leftPressedFirst = p->m_leftPressedFirst;
    yVelocity = p->m_yVelocity;
    platformerXVelocity = p->m_platformerXVelocity;
    lastJumpTime = p->m_lastJumpTime;
}

void PlayerInputState::restore(PlayerObject* p) const {
    if (!p) return;
    p->m_holdingButtons = holdingButtons;
    p->m_jumpBuffered = jumpBuffered;
    p->m_stateRingJump = stateRingJump;
    p->m_wasJumpBuffered = wasJumpBuffered;
    p->m_stateJumpBuffered = stateJumpBuffered;
    p->m_stateRingJump2 = statePreJump;
    p->m_holdingLeft = holdingLeft;
    p->m_holdingRight = holdingRight;
    p->m_leftPressedFirst = leftPressedFirst;
    p->m_yVelocity = yVelocity;
    p->m_platformerXVelocity = platformerXVelocity;
    p->m_lastJumpTime = lastJumpTime;
}

Bot& Bot::get() {
    static Bot instance;
    return instance;
}

void Bot::setMacro(core::Macro macro) {
    macro.sanitize();
    m_macro = std::move(macro);
}

void Bot::enterLevel(PlayLayer* layer) {
    this->leaveLevel(m_layer); // in case the last level closed without onQuit
    m_layer = layer;
    m_settings = Settings::read();
    clicks::reload();

    // A macro belongs to one level. Do not carry it into another.
    if (m_macro.levelID != layer->m_level->m_levelID.value() ||
        m_macro.levelName != std::string(layer->m_level->m_levelName)) {
        this->turnOff();
        m_macro = {};
        m_macro.levelID = layer->m_level->m_levelID.value();
        m_macro.levelName = std::string(layer->m_level->m_levelName);
    }

    m_overlay = ChartOverlay::create();
    m_overlay->setID("chart"_spr);
    layer->addChild(m_overlay, 1000);

    m_status = CCLabelBMFont::create("", "bigFont.fnt");
    m_status->setID("recording-status"_spr);
    m_status->setAnchorPoint({0.f, 1.f});
    m_status->setScale(.3f);
    m_status->setOpacity(160);
    m_status->setPosition({4.f, CCDirector::get()->getWinSize().height - 4.f});
    layer->addChild(m_status, 1000);
}

void Bot::leaveLevel(PlayLayer* layer) {
    if (!layer || layer != m_layer) return;
    if (m_mode == Mode::Record) {
        this->backupRecording();
        this->turnOff();
    }
    m_layer = nullptr;
    m_overlay = nullptr;
    m_status = nullptr;
}

void Bot::beginReset() {
    m_resetting = true;
    m_loadedCheckpoint = nullptr;
    if (m_requested) m_mode = *m_requested;
    m_requested.reset();
}

void Bot::endReset(PlayLayer* layer) {
    m_resetting = false;
    if (this->active()) {
        // Vanilla "Click Between Steps" splits steps in half. Macros count whole steps.
        layer->m_clickBetweenSteps = false;
    }

    if (m_loadedCheckpoint && m_loadedCheckpoint->tick >= 0) {
        auto const& cp = *m_loadedCheckpoint;
        m_tick = cp.tick;
        if (this->active()) {
            GameToolbox::fast_srand(cp.seed);
            cp.player1.restore(layer->m_player1);
            cp.player2.restore(layer->m_player2);
        }
        if (m_mode == Mode::Record) m_recorder.rewind(m_tick);
        if (this->replaying()) {
            m_player.seek(m_tick);
            m_judge.rewind(this->nowMs());
        }
    }
    else {
        m_tick = 0;
        m_settings = Settings::read();
        if (m_mode == Mode::Record) {
            m_recorder.restart();
            m_macro.seed = random::generate<std::uint32_t>();
        }
        if (this->replaying()) {
            m_player.seek(0);
            m_judge.load(core::Chart::fromMacro(m_macro, m_settings.holdMs), m_settings.windows);
        }
        // Random triggers draw from this seed, so they repeat on playback.
        if (this->active()) GameToolbox::fast_srand(m_macro.seed);
        if (m_overlay) m_overlay->rebuild(m_judge.chart(), m_settings);
    }
    m_loadedCheckpoint = nullptr;
}

CheckpointState Bot::captureCheckpoint(PlayLayer* layer) const {
    CheckpointState state;
    state.tick = m_tick;
    state.seed = GameToolbox::getfast_srand();
    state.player1.save(layer->m_player1);
    state.player2.save(layer->m_player2);
    return state;
}

void Bot::inject(PlayLayer* layer, core::InputEvent const& event) {
    m_injecting = true;
    layer->handleButton(event.down, event.button, !event.player2);
    m_injecting = false;

    if (m_mode != Mode::Playback) return;
    if (m_settings.playbackSounds) clicks::play(event.down, m_settings.clickVolume);
    int lane = m_judge.chart().laneFor(core::keyIndex(event.button, event.player2));
    if (event.down) m_judge.press(lane, this->nowMs());
    else m_judge.release(lane, this->nowMs());
    if (m_overlay) m_overlay->setPressed(lane, event.down);
}

void Bot::step(PlayLayer* layer) {
    if (m_resetting) return;
    if (this->active() && !layer->m_playerDied && !layer->m_hasCompletedLevel) {
        auto apply = [&](core::InputEvent const& e) { this->inject(layer, e); };
        if (m_mode == Mode::Record) m_recorder.step(m_tick, apply);
        else m_player.step(m_tick, apply);

        if (m_mode == Mode::Interactive) {
            int missed = m_judge.update(this->nowMs() - m_settings.offsetMs);
            if (missed > 0 && m_overlay) m_overlay->showJudgement({core::Judgement::Miss, 0});
        }
    }
    ++m_tick;
}

bool Bot::handleInput(PlayLayer* layer, int button, bool player2, bool down) {
    if (m_injecting || !this->active() || !core::validButton(button)) return true;

    if (m_mode == Mode::Record) {
        if (m_resetting || layer->m_playerDied || layer->m_hasCompletedLevel) {
            m_recorder.trackOnly(button, player2, down);
            return true;
        }
        m_recorder.input(button, player2, down); // applied in step()
        return false;
    }

    if (m_resetting) return true;
    if (m_mode == Mode::Interactive) this->liveInput(button, player2, down);
    return false; // the macro is driving
}

void Bot::liveInput(int button, bool player2, bool down) {
    if (m_settings.liveSounds) clicks::play(down, m_settings.clickVolume);

    int lane = m_judge.chart().laneFor(core::keyIndex(button, player2));
    double ms = this->nowMs() - m_settings.offsetMs;
    if (m_overlay) m_overlay->setPressed(lane, down);
    if (down) {
        auto hit = m_judge.press(lane, ms);
        if (hit.judgement != core::Judgement::None && m_overlay) {
            m_overlay->hit(lane, hit.judgement);
            m_overlay->showJudgement(hit);
        }
    }
    else if (m_judge.release(lane, ms) && m_overlay) {
        m_overlay->showDropped();
    }
}

void Bot::levelCompleted() {
    if (m_mode == Mode::Record) {
        // Stop here, otherwise the next attempt would wipe the finished macro.
        this->turnOff();
        auto saved = storage::save(m_macro, storage::defaultName(m_macro));
        if (saved) {
            Notification::create(fmt::format("Macro saved ({} inputs)", m_macro.events.size()), NotificationIcon::Success)->show();
        }
        else {
            log::error("Could not save macro: {}", saved.unwrapErr());
            Notification::create("Could not save the macro. Open the ClickChart menu and try Save.", NotificationIcon::Error, 4.f)->show();
        }
    }
    else if (m_mode == Mode::Interactive) {
        auto const& s = m_judge.score();
        Notification::create(
            fmt::format("{:.2f}%   {}x combo   {} missed", s.accuracy(), s.maxCombo, s.miss),
            NotificationIcon::Info, 4.f
        )->show();
    }
}

void Bot::backupRecording() {
    if (m_mode != Mode::Record || m_macro.empty()) return;
    auto saved = storage::save(m_macro, storage::defaultName(m_macro) + " (unfinished)");
    if (!saved) log::error("Could not back up macro: {}", saved.unwrapErr());
}

void Bot::render(PlayLayer* layer) {
    if (m_status) {
        bool recording = m_mode == Mode::Record;
        m_status->setVisible(recording);
        if (recording) m_status->setString(fmt::format("REC  {} inputs", m_macro.events.size()).c_str());
    }
    if (m_overlay) {
        bool show = m_mode == Mode::Interactive || (m_mode == Mode::Playback && m_settings.chartInPlayback);
        m_overlay->setVisible(show);
        if (show) m_overlay->render(m_judge, this->nowMs(), m_mode == Mode::Interactive);
    }
}
