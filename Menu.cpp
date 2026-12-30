#include "Menu.hpp"
#include "Storage.hpp"
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/ui/ScrollLayer.hpp>

using namespace geode::prelude;

static CCMenuItemSpriteExtra* textButton(char const* text, char const* background, float scale, geode::Function<void()> action) {
    auto sprite = ButtonSprite::create(text, "bigFont.fnt", background, .8f);
    sprite->setScale(scale);
    return CCMenuItemExt::createSpriteExtra(sprite, [action = std::move(action)](auto) mutable { action(); });
}

static std::string fileLabel(std::filesystem::path const& path) {
    std::string full = string::pathToString(path);
    auto slash = full.find_last_of("/\\");
    auto name = full.substr(slash == std::string::npos ? 0 : slash + 1);
    return name.substr(0, name.find(".gdr.json"));
}

MacroMenu* MacroMenu::create(PauseLayer* pause) {
    auto ret = new MacroMenu();
    if (ret->init(pause)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool MacroMenu::init(PauseLayer* pause) {
    if (!Popup::init(320.f, 220.f)) return false;
    m_pause = pause;
    this->setTitle("ClickChart");

    m_info = CCLabelBMFont::create("", "chatFont.fnt");
    m_info->setScale(.7f);
    m_info->setAlignment(kCCTextAlignmentCenter);
    m_mainLayer->addChildAtPosition(m_info, Anchor::Center, {0.f, 52.f});

    auto row = [this](float y, std::initializer_list<CCNode*> buttons) {
        auto menu = CCMenu::create();
        menu->setContentSize({300.f, 40.f});
        menu->setLayout(RowLayout::create()->setGap(8.f));
        for (auto button : buttons) menu->addChild(button);
        menu->updateLayout();
        m_mainLayer->addChildAtPosition(menu, Anchor::Center, {0.f, y});
    };

    row(12.f, {
        textButton("Record", "GJ_button_06.png", .65f, [this] { this->start(Mode::Record); }),
        textButton("Playback", "GJ_button_02.png", .65f, [this] { this->start(Mode::Playback); }),
    });
    row(-28.f, {
        textButton("Interactive", "GJ_button_01.png", .75f, [this] { this->start(Mode::Interactive); }),
        textButton("Off", "GJ_button_04.png", .65f, [this] { this->start(Mode::Off); }),
    });
    row(-72.f, {
        textButton("Save", "GJ_button_05.png", .5f, [this] { this->save(); }),
        textButton("Load", "GJ_button_05.png", .5f, [this] { if (auto menu = LoadMenu::create(this)) menu->show(); }),
        textButton("Folder", "GJ_button_05.png", .5f, [] { file::openFolder(Mod::get()->getConfigDir()); }),
        textButton("Settings", "GJ_button_05.png", .5f, [] { openSettingsPopup(Mod::get()); }),
    });

    this->refresh();
    return true;
}

void MacroMenu::refresh() {
    auto& bot = Bot::get();
    char const* modes[] = {"Off", "Recording", "Playback", "Interactive"};
    std::string macro = "No macro yet. Press Record, then beat the level.";
    if (!bot.macro().empty()) {
        macro = fmt::format("{} inputs, {:.1f} seconds", bot.macro().events.size(), bot.macro().lengthTicks / core::kTicksPerSecond);
    }
    m_info->setString(fmt::format("Mode: {}\n{}", modes[static_cast<int>(bot.mode())], macro).c_str());
}

void MacroMenu::start(Mode mode) {
    auto layer = PlayLayer::get();
    if (!layer) return;
    auto& bot = Bot::get();

    if (mode == Mode::Playback || mode == Mode::Interactive) {
        if (bot.macro().empty()) {
            FLAlertLayer::create("ClickChart", "There is no macro for this level yet. <cy>Record</c> one or <cy>Load</c> one first.", "OK")->show();
            return;
        }
    }

    auto go = [this, mode, layer] {
        auto& bot = Bot::get();
        bot.backupRecording(); // does nothing unless a recording is in progress
        bot.requestMode(mode);
        // Every mode starts from a clean attempt at step 0.
        layer->removeAllCheckpoints();
        auto pause = m_pause;
        this->onClose(nullptr);
        pause->onRestartFull(nullptr);
    };

    if (mode == Mode::Record && !bot.macro().empty()) {
        createQuickPopup("Record", "Start a <cr>new recording</c>? The macro in memory is cleared. Saved files are kept.",
            "Cancel", "Record", [go](auto, bool yes) mutable { if (yes) go(); });
        return;
    }
    go();
}

void MacroMenu::save() {
    auto const& macro = Bot::get().macro();
    if (macro.empty()) {
        Notification::create("Nothing to save yet", NotificationIcon::Warning)->show();
        return;
    }
    // Never overwrite an earlier save from this button.
    auto base = storage::defaultName(macro), name = base;
    auto files = storage::list();
    auto taken = [&](std::string const& n) {
        return std::ranges::any_of(files, [&](auto const& f) { return fileLabel(f) == n; });
    };
    for (int i = 2; taken(name); ++i) name = fmt::format("{} ({})", base, i);

    if (auto result = storage::save(macro, name)) {
        Notification::create(fmt::format("Saved as {}", name), NotificationIcon::Success)->show();
    }
    else {
        FLAlertLayer::create("Could not save", result.unwrapErr(), "OK")->show();
    }
}

LoadMenu* LoadMenu::create(MacroMenu* parent) {
    auto ret = new LoadMenu();
    if (ret->init(parent)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool LoadMenu::init(MacroMenu* parent) {
    if (!Popup::init(300.f, 230.f)) return false;
    m_parent = parent;
    this->setTitle("Load Macro");

    auto files = storage::list();
    if (files.empty()) {
        auto label = CCLabelBMFont::create("No saved macros", "bigFont.fnt");
        label->setScale(.4f);
        m_mainLayer->addChildAtPosition(label, Anchor::Center);
        return true;
    }

    constexpr float width = 260.f, height = 165.f, rowHeight = 28.f;
    auto scroll = ScrollLayer::create({width, height});
    float total = std::max(height, files.size() * rowHeight);
    scroll->m_contentLayer->setContentSize({width, total});
    auto menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    menu->setContentSize({width, total});
    for (std::size_t i = 0; i < files.size(); ++i) {
        auto label = CCLabelBMFont::create(fileLabel(files[i]).c_str(), "bigFont.fnt");
        label->limitLabelWidth(width - 20.f, .45f, .1f);
        auto item = CCMenuItemExt::createSpriteExtra(label, [this, path = files[i]](auto) { this->pick(path); });
        item->setPosition({width / 2.f, total - (i + .5f) * rowHeight});
        menu->addChild(item);
    }
    scroll->m_contentLayer->addChild(menu);
    scroll->moveToTop();
    scroll->setPosition({20.f, 18.f});
    m_mainLayer->addChild(scroll);
    return true;
}

void LoadMenu::pick(std::filesystem::path const& path) {
    auto loaded = storage::load(path);
    if (!loaded) {
        FLAlertLayer::create("Could not load", loaded.unwrapErr(), "OK")->show();
        return;
    }
    auto layer = PlayLayer::get();
    if (!layer) return;
    auto macro = std::move(loaded).unwrap();
    int levelID = layer->m_level->m_levelID.value();
    bool otherLevel = macro.levelID != levelID;
    // From here on it is this level's macro.
    macro.levelID = levelID;
    macro.levelName = std::string(layer->m_level->m_levelName);

    auto& bot = Bot::get();
    bot.backupRecording();
    bot.turnOff();
    bot.setMacro(std::move(macro));
    m_parent->refresh();
    Notification::create(
        otherLevel ? "Loaded, but it was recorded on another level" : "Macro loaded",
        otherLevel ? NotificationIcon::Warning : NotificationIcon::Success
    )->show();
    this->onClose(nullptr);
}
