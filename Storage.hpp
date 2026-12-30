#pragma once
#include "../core/Macro.hpp"
#include <Geode/Geode.hpp>

namespace storage {
    std::filesystem::path macroDir();
    std::string defaultName(core::Macro const& macro);
    geode::Result<> save(core::Macro const& macro, std::string const& name);
    geode::Result<core::Macro> load(std::filesystem::path const& path);
    std::vector<std::filesystem::path> list();
}
