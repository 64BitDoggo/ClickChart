#include "Bot.hpp"
#include "Menu.hpp"
#include <Geode/modify/CheckpointObject.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GJGameLevel.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

// Ties our own state to each practice checkpoint.
class $modify(ChartCheckpoint, CheckpointObject) {
    struct Fields {
        CheckpointState state;
    };
};

class $modify(ChartGameLayer, GJBaseGameLayer) {
    // The PlayLayer if this is the level being played, or null in the editor.
    PlayLayer* playing() {
        auto layer = PlayLayer::get();
        return layer && static_cast<GJBaseGameLayer*>(layer) == this ? layer : nullptr;
    }

    // Runs once per physics step, before the step's logic. Recording and playback
    // both apply inputs here and nowhere else.
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (auto layer = this->playing()) Bot::get().step(layer);
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        auto layer = this->playing();
        if (!layer || Bot::get().handleInput(layer, button, !isPlayer1, down)) {
            GJBaseGameLayer::handleButton(down, button, isPlayer1);
        }
    }
};

class $modify(ChartPlayLayer, PlayLayer) {
    struct Fields {
        PlayLayer* self = nullptr;
        // Also covers exits that skip onQuit, such as jumping to the editor.
        ~Fields() { Bot::get().leaveLevel(self); }
    };

    void setupHasCompleted() {
        // Before the original, because that is what starts the first attempt.
        m_fields->self = this;
        Bot::get().enterLevel(this);
        PlayLayer::setupHasCompleted();
    }

    void resetLevel() {
        Bot::get().beginReset();
        PlayLayer::resetLevel();
        Bot::get().endReset(this);
    }

    CheckpointObject* createCheckpoint() {
        auto checkpoint = PlayLayer::createCheckpoint();
        if (checkpoint) {
            static_cast<ChartCheckpoint*>(checkpoint)->m_fields->state = Bot::get().captureCheckpoint(this);
        }
        return checkpoint;
    }

    void loadFromCheckpoint(CheckpointObject* checkpoint) {
        PlayLayer::loadFromCheckpoint(checkpoint);
        if (checkpoint) {
            Bot::get().checkpointLoaded(&static_cast<ChartCheckpoint*>(checkpoint)->m_fields->state);
        }
    }

    void togglePracticeMode(bool enabled) {
        // Leaving practice restarts the level, which clears an unfinished recording.
        if (!enabled) Bot::get().backupRecording();
        PlayLayer::togglePracticeMode(enabled);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        Bot::get().render(this);
    }

    // Safe mode: a run driven by a macro never counts as a real completion.
    void levelComplete() {
        bool testMode = m_isTestMode;
        if (Bot::get().replaying()) m_isTestMode = true;
        PlayLayer::levelComplete();
        m_isTestMode = testMode;
        Bot::get().levelCompleted();
    }

    void showNewBest(bool newReward, int orbs, int diamonds, bool demonKey, bool noRetry, bool noTitle) {
        if (Bot::get().replaying()) return;
        PlayLayer::showNewBest(newReward, orbs, diamonds, demonKey, noRetry, noTitle);
    }

    void onQuit() {
        Bot::get().leaveLevel(this);
        PlayLayer::onQuit();
    }
};

class $modify(GJGameLevel) {
    void savePercentage(int percent, bool isPracticeMode, int clicks, int attempts, bool isChkValid) {
        if (PlayLayer::get() && Bot::get().replaying()) return;
        GJGameLevel::savePercentage(percent, isPracticeMode, clicks, attempts, isChkValid);
    }
};

class $modify(PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto sprite = ButtonSprite::create("Macro", "goldFont.fnt", "GJ_button_01.png", .8f);
        sprite->setScale(.6f);
        auto button = CCMenuItemExt::createSpriteExtra(sprite, [this](auto) {
            if (auto popup = MacroMenu::create(this)) popup->show();
        });
        button->setID("macro-button"_spr);

        if (auto menu = this->getChildByID("right-button-menu")) {
            menu->addChild(button);
            menu->updateLayout();
        }
        else {
            auto own = CCMenu::create();
            own->setPosition({CCDirector::get()->getWinSize().width - 40.f, 40.f});
            own->addChild(button);
            this->addChild(own, 10);
        }
    }
};
