#pragma once
#include "Bot.hpp"

class MacroMenu : public geode::Popup {
public:
    static MacroMenu* create(PauseLayer* pause);

    void refresh();

protected:
    bool init(PauseLayer* pause);

private:
    void start(Mode mode);
    void save();

    PauseLayer* m_pause = nullptr; // sits underneath this popup, so it outlives it
    cocos2d::CCLabelBMFont* m_info = nullptr;
};

class LoadMenu : public geode::Popup {
public:
    static LoadMenu* create(MacroMenu* parent);

protected:
    bool init(MacroMenu* parent);

private:
    void pick(std::filesystem::path const& path);

    MacroMenu* m_parent = nullptr;
};
