#include "Storage.hpp"
#include <cmath>

using namespace geode::prelude;

static constexpr std::string_view EXTENSION = ".gdr.json";

namespace storage {

std::filesystem::path macroDir() {
    auto dir = Mod::get()->getConfigDir() / "macros";
    (void)file::createDirectoryAll(dir);
    return dir;
}

std::string defaultName(core::Macro const& macro) {
    std::string name;
    for (char c : macro.levelName) {
        // Plain ASCII only: a level name may hold characters a file name cannot.
        bool ok = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == ' ' || c == '-' || c == '_';
        name += ok ? c : '_';
    }
    if (name.empty()) name = "level";
    return fmt::format("{} {}", name, macro.levelID);
}

// The layout follows the JSON form of the GDReplayFormat used by other bots.
Result<> save(core::Macro const& macro, std::string const& name) {
    auto inputs = matjson::Value::array();
    for (auto const& e : macro.events) {
        inputs.push(matjson::makeObject({
            {"frame", e.tick}, {"btn", e.button}, {"2p", e.player2}, {"down", e.down},
        }));
    }
    auto json = matjson::makeObject({
        {"gameVersion", GEODE_COMP_GD_VERSION / 10000.0},
        {"description", ""},
        {"version", 1.0},
        {"duration", macro.lengthTicks / core::kTicksPerSecond},
        {"bot", matjson::makeObject({{"name", "ClickChart"}, {"version", Mod::get()->getVersion().toNonVString()}})},
        {"level", matjson::makeObject({{"id", macro.levelID}, {"name", macro.levelName}})},
        {"author", ""},
        {"seed", static_cast<std::int64_t>(macro.seed)},
        {"coins", 0},
        {"ldm", false},
        {"framerate", core::kTicksPerSecond},
        {"inputs", inputs},
    });
    auto path = macroDir() / (name + std::string(EXTENSION));
    auto written = file::writeStringSafe(path, json.dump(matjson::NO_INDENTATION));
    if (!written) return Err(written.unwrapErr());
    return Ok();
}

Result<core::Macro> load(std::filesystem::path const& path) {
    GEODE_UNWRAP_INTO(auto json, file::readJson(path));
    if (!json["inputs"].isArray()) return Err("This file has no input list");

    // Files from bots that ran at another rate are converted to 240 steps a second.
    double rate = json["framerate"].asDouble().unwrapOr(core::kTicksPerSecond);
    if (!(rate > 0)) return Err("This file has an invalid framerate");
    double scale = core::kTicksPerSecond / rate;

    core::Macro macro;
    macro.levelID = static_cast<int>(json["level"]["id"].asInt().unwrapOr(0));
    macro.levelName = json["level"]["name"].asString().unwrapOr("");
    macro.seed = static_cast<std::uint64_t>(json["seed"].asInt().unwrapOr(0));
    macro.lengthTicks = static_cast<int>(json["duration"].asDouble().unwrapOr(0) * core::kTicksPerSecond + 0.5);
    for (auto const& input : json["inputs"]) {
        core::InputEvent e;
        e.tick = static_cast<int>(std::lround(input["frame"].asDouble().unwrapOr(-1) * scale));
        e.button = static_cast<int>(input["btn"].asInt().unwrapOr(0));
        e.player2 = input["2p"].asBool().unwrapOr(false);
        e.down = input["down"].asBool().unwrapOr(false);
        macro.events.push_back(e);
    }
    macro.sanitize();
    if (macro.empty()) return Err("This file has no usable inputs");
    return Ok(std::move(macro));
}

std::vector<std::filesystem::path> list() {
    std::vector<std::filesystem::path> found;
    for (auto const& path : file::readDirectory(macroDir()).unwrapOrDefault()) {
        if (string::pathToString(path).ends_with(EXTENSION)) found.push_back(path);
    }
    std::ranges::sort(found);
    return found;
}

} // namespace storage
