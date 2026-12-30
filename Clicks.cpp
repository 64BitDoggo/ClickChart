#include "Clicks.hpp"
#include <Geode/Geode.hpp>
#include <Geode/utils/random.hpp>

using namespace geode::prelude;

static std::vector<std::string> s_clicks, s_releases;

static void collect(std::filesystem::path const& dir) {
    for (auto const& path : file::readDirectory(dir).unwrapOrDefault()) {
        std::string full = string::pathToString(path);
        auto slash = full.find_last_of("/\\");
        auto name = string::toLower(full.substr(slash == std::string::npos ? 0 : slash + 1));
        if (!name.ends_with(".wav") && !name.ends_with(".ogg") && !name.ends_with(".mp3")) continue;
        if (name.starts_with("click")) s_clicks.push_back(full);
        else if (name.starts_with("release")) s_releases.push_back(full);
    }
}

void clicks::reload() {
    s_clicks.clear();
    s_releases.clear();
    auto custom = Mod::get()->getConfigDir() / "clicks";
    (void)file::createDirectoryAll(custom);
    collect(custom);
    if (s_clicks.empty() && s_releases.empty()) collect(Mod::get()->getResourcesDir());

    // Load now, so the first click of a level does not stutter.
    auto engine = FMODAudioEngine::sharedEngine();
    for (auto const& path : s_clicks) engine->preloadEffect(path);
    for (auto const& path : s_releases) engine->preloadEffect(path);
}

void clicks::play(bool down, float volume) {
    auto const& pool = down ? s_clicks : s_releases;
    if (pool.empty() || volume <= 0.f) return;
    auto const& path = pool[random::generate<std::size_t>(0, pool.size())];
    FMODAudioEngine::sharedEngine()->playEffect(path, 1.f, 0.f, volume);
}
