#include "ChartOverlay.hpp"

using namespace geode::prelude;

static constexpr float LANE_WIDTH = 34.f;
static constexpr float HIT_Y = 46.f;   // height of the hit line
static constexpr float TOP_Y = 300.f;  // where notes appear
static constexpr float NOTE_HALF = 5.f;
static constexpr float BURST_MS = 180.f;

static ccColor3B judgementColor(core::Judgement j) {
    switch (j) {
        case core::Judgement::Perfect: return {255, 225, 90};
        case core::Judgement::Great: return {110, 240, 130};
        case core::Judgement::Good: return {100, 190, 255};
        default: return {255, 90, 90};
    }
}

ChartOverlay* ChartOverlay::create() {
    auto ret = new ChartOverlay();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool ChartOverlay::init() {
    if (!CCNode::init()) return false;
    this->setAnchorPoint({0.f, 0.f});

    m_draw = CCDrawNode::create();
    m_draw->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
    this->addChild(m_draw, 0);

    m_keyLabels = CCNode::create();
    this->addChild(m_keyLabels, 1);

    auto label = [this](char const* font, float scale) {
        auto l = CCLabelBMFont::create("", font);
        l->setScale(scale);
        this->addChild(l, 2);
        return l;
    };
    m_judgement = label("bigFont.fnt", .4f);
    m_combo = label("goldFont.fnt", .8f);
    m_accuracy = label("bigFont.fnt", .3f);
    m_judgement->setOpacity(0);
    return true;
}

float ChartOverlay::laneX(std::size_t lane) const {
    return (static_cast<float>(lane) + .5f) * LANE_WIDTH;
}

void ChartOverlay::rebuild(core::Chart const& chart, Settings const& settings) {
    m_approachMs = settings.approachMs;
    m_opacity = settings.opacity;
    m_showStats = settings.showStats;
    m_lastMs = 0;
    m_lanes.clear();
    m_keyLabels->removeAllChildren();
    m_judgement->stopAllActions();
    m_judgement->setOpacity(0);

    for (std::size_t i = 0; i < chart.lanes.size(); ++i) {
        int key = chart.lanes[i].key;
        LaneView view;
        view.color = core::keyPlayer2(key) ? ccColor3B {255, 120, 210} : ccColor3B {90, 215, 255};
        if (core::keyButton(key) != core::Jump) view.color = core::keyPlayer2(key) ? ccColor3B {255, 170, 110} : ccColor3B {170, 150, 255};
        m_lanes.push_back(view);

        if (chart.lanes.size() > 1) {
            char const* names[] = {"Jump", "Left", "Right"};
            auto text = fmt::format("P{} {}", core::keyPlayer2(key) ? 2 : 1, names[core::keyButton(key) - 1]);
            auto label = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
            label->setScale(.2f);
            label->setPosition({this->laneX(i), HIT_Y - 16.f});
            m_keyLabels->addChild(label);
        }
    }

    // Same layout at any scale: pinned to the bottom, on the chosen side.
    float width = std::max<std::size_t>(chart.lanes.size(), 1) * LANE_WIDTH;
    auto win = CCDirector::get()->getWinSize();
    float scaled = width * settings.scale;
    float x = win.width - scaled - 22.f;
    if (settings.side == "Left") x = 22.f;
    if (settings.side == "Center") x = (win.width - scaled) / 2.f;
    this->setScale(settings.scale);
    this->setPosition({x, 0.f});

    // Text sits beside the lanes, on the inner side, so it never covers a note.
    float textX = settings.side == "Right" ? -44.f : width + 44.f;
    m_combo->setPosition({textX, HIT_Y + 38.f});
    m_judgement->setPosition({textX, HIT_Y + 14.f});
    m_accuracy->setPosition({textX, HIT_Y - 4.f});
}

void ChartOverlay::rect(float x0, float y0, float x1, float y1, ccColor3B color, float alpha) {
    if (y1 <= y0 || alpha <= 0.f) return;
    CCPoint corners[] = {{x0, y0}, {x0, y1}, {x1, y1}, {x1, y0}};
    ccColor4F fill {color.r / 255.f, color.g / 255.f, color.b / 255.f, alpha};
    m_draw->drawPolygon(corners, 4, fill, 0.f, fill);
}

void ChartOverlay::render(core::Judge const& judge, double nowMs, bool showScore) {
    float elapsed = static_cast<float>(std::clamp(nowMs - m_lastMs, 0.0, 100.0));
    m_lastMs = nowMs;
    m_draw->clear();

    auto const& lanes = judge.chart().lanes;
    std::size_t count = std::min(lanes.size(), m_lanes.size());
    if (count > 0) this->rect(0.f, 0.f, count * LANE_WIDTH, TOP_Y, {8, 8, 16}, m_opacity);

    auto yFor = [&](double ms) {
        return HIT_Y + static_cast<float>((ms - nowMs) / m_approachMs) * (TOP_Y - HIT_Y);
    };

    for (std::size_t i = 0; i < count; ++i) {
        auto& view = m_lanes[i];
        float left = i * LANE_WIDTH, right = left + LANE_WIDTH;
        this->rect(left, 0.f, left + .6f, TOP_Y, {255, 255, 255}, .18f);
        this->rect(right - .6f, 0.f, right, TOP_Y, {255, 255, 255}, .18f);
        if (view.pressed) this->rect(left, HIT_Y, right, HIT_Y + 90.f, view.color, .16f);

        // Notes in a lane never overlap, so their ends are sorted as well.
        auto const& notes = lanes[i].notes;
        auto it = std::lower_bound(notes.begin(), notes.end(), nowMs - 200.0,
            [](core::Note const& n, double ms) { return n.endMs < ms; });
        for (; it != notes.end() && it->startMs <= nowMs + m_approachMs; ++it) {
            bool wasHit = it->judgement != core::Judgement::None && it->judgement != core::Judgement::Miss;
            bool dim = it->judgement == core::Judgement::Miss || it->dropped;
            if (wasHit && !it->hold) continue;

            float alpha = dim ? .3f : 1.f;
            ccColor3B color = dim ? ccColor3B {130, 130, 140} : view.color;
            float head = yFor(it->startMs);
            if (it->hold) {
                float bottom = wasHit ? HIT_Y : std::max(head, 0.f);
                float top = std::min(yFor(it->endMs), TOP_Y);
                this->rect(left + 9.f, bottom, right - 9.f, top, color, alpha * (it->holding ? .85f : .5f));
            }
            if (!wasHit && head > 0.f) {
                float top = std::min(head + NOTE_HALF, TOP_Y);
                this->rect(left + 3.f, head - NOTE_HALF, right - 3.f, top, color, alpha);
                this->rect(left + 3.f, std::min(head + 2.f, TOP_Y), right - 3.f, top, {255, 255, 255}, alpha * .45f);
            }
        }

        // Hit line on top of the notes
        this->rect(left + 1.f, HIT_Y - 1.2f, right - 1.f, HIT_Y + 1.2f, {255, 255, 255}, view.pressed ? 1.f : .7f);
        if (view.burst > 0.f) {
            float grow = (1.f - view.burst) * 10.f;
            this->rect(left - grow, HIT_Y - NOTE_HALF - grow, right + grow, HIT_Y + NOTE_HALF + grow, view.burstColor, view.burst * .6f);
            view.burst = std::max(0.f, view.burst - elapsed / BURST_MS);
        }
    }

    bool stats = showScore && m_showStats;
    m_accuracy->setVisible(stats);
    m_combo->setVisible(stats && judge.score().combo >= 5);
    if (stats) {
        m_accuracy->setString(fmt::format("{:.2f}%", judge.score().accuracy()).c_str());
        m_combo->setString(fmt::format("{}", judge.score().combo).c_str());
    }
}

void ChartOverlay::setPressed(int lane, bool down) {
    if (lane >= 0 && lane < static_cast<int>(m_lanes.size())) m_lanes[lane].pressed = down;
}

void ChartOverlay::hit(int lane, core::Judgement judgement) {
    if (lane < 0 || lane >= static_cast<int>(m_lanes.size())) return;
    m_lanes[lane].burst = 1.f;
    m_lanes[lane].burstColor = judgementColor(judgement);
}

void ChartOverlay::popup(char const* text, ccColor3B color) {
    m_judgement->stopAllActions();
    m_judgement->setString(text);
    m_judgement->setColor(color);
    m_judgement->setOpacity(255);
    m_judgement->setScale(.5f);
    m_judgement->runAction(CCScaleTo::create(.08f, .4f));
    m_judgement->runAction(CCSequence::create(CCDelayTime::create(.25f), CCFadeOut::create(.2f), nullptr));
}

void ChartOverlay::showJudgement(core::HitResult const& result) {
    char const* text = "Miss";
    if (result.judgement == core::Judgement::Perfect) text = "Perfect";
    if (result.judgement == core::Judgement::Great) text = result.offsetMs < 0 ? "Great -" : "Great +";
    if (result.judgement == core::Judgement::Good) text = result.offsetMs < 0 ? "Early" : "Late";
    this->popup(text, judgementColor(result.judgement));
}

void ChartOverlay::showDropped() {
    this->popup("Dropped", judgementColor(core::Judgement::Miss));
}
