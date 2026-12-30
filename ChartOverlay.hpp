#pragma once
#include "Bot.hpp"

// Draws the note highway. It only reads the Judge, it never changes it.
class ChartOverlay : public cocos2d::CCNode {
public:
    static ChartOverlay* create();

    void rebuild(core::Chart const& chart, Settings const& settings);
    void render(core::Judge const& judge, double nowMs, bool showScore);

    void setPressed(int lane, bool down);
    void hit(int lane, core::Judgement judgement);
    void showJudgement(core::HitResult const& result);
    void showDropped();

protected:
    bool init() override;

private:
    struct LaneView {
        cocos2d::ccColor3B color;
        bool pressed = false;
        float burst = 0.f; // 1 right after a hit, fades to 0
        cocos2d::ccColor3B burstColor;
    };

    void rect(float x0, float y0, float x1, float y1, cocos2d::ccColor3B color, float alpha);
    void popup(char const* text, cocos2d::ccColor3B color);
    float laneX(std::size_t lane) const;

    std::vector<LaneView> m_lanes;
    cocos2d::CCDrawNode* m_draw = nullptr;
    cocos2d::CCNode* m_keyLabels = nullptr;
    cocos2d::CCLabelBMFont* m_judgement = nullptr;
    cocos2d::CCLabelBMFont* m_combo = nullptr;
    cocos2d::CCLabelBMFont* m_accuracy = nullptr;
    float m_approachMs = 900.f;
    float m_opacity = .55f;
    bool m_showStats = true;
    double m_lastMs = 0;
};
