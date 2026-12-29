// SPDX-License-Identifier: MIT
#pragma once
#include "settings.hpp"
#include "jobs.hpp"
#include "flight.hpp"
#include "tactics.hpp"
#include "dynamics.hpp"
#include "ambient.hpp"
#include "acoustics.hpp"

namespace rift::sdk {
struct Module {
    std::string_view name,header,owner,thread,summary,example;
};
std::span<const Module> modules();
std::string scheduleJson();
std::string manifest(const Settings&,ActionMap={},std::string_view filter={});
std::string configurationSchema();
std::string exampleConfig();
void exportSdk(const std::filesystem::path&);
std::string diagnostic(std::string_view source,std::string_view message);
std::string utf8(std::wstring_view);
std::string describe(std::span<const std::wstring>,const Settings&,ActionMap={});
}
