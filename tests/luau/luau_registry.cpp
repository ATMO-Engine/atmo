#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "luau/bindings/EntityLuauRegistry.hpp"
#include "spdlog/sinks/ringbuffer_sink.h"
#include "spdlog/spdlog.h"

using atmo::luau::LuaEntry;
using atmo::luau::LuauRegistry;

TEST_CASE("LuauRegistry warns when a binding name is registered twice", "[luau]")
{
    auto sink = std::make_shared<spdlog::sinks::ringbuffer_sink_mt>(16);
    sink->set_pattern("%l %v");
    auto &sinks = spdlog::default_logger()->sinks();
    sinks.push_back(sink);

    // The entry stays in the registry for the rest of the run, so it registers nothing.
    static constexpr const char *name = "AtmoTestDuplicateBinding";
    bool first_called = false;
    bool second_called = false;
    auto &registry = LuauRegistry::Instance();
    registry.registerType(name, LuaEntry{ name, nullptr, [&first_called](lua_State *) { first_called = true; }, nullptr });
    const auto after_first = sink->last_formatted();
    registry.registerType(name, LuaEntry{ name, nullptr, [&second_called](lua_State *) { second_called = true; }, nullptr });
    const auto after_second = sink->last_formatted();

    sinks.erase(std::remove(sinks.begin(), sinks.end(), sink), sinks.end());

    REQUIRE(after_first.empty());
    REQUIRE(after_second.size() == 1);
    REQUIRE(after_second.front().starts_with("warning "));
    REQUIRE(after_second.front().find(name) != std::string::npos);

    const LuaEntry *entry = registry.find(name);
    REQUIRE(entry != nullptr);
    entry->register_type(nullptr);
    REQUIRE_FALSE(first_called);
    REQUIRE(second_called);

    // Leave a no-op behind, so a later registerAll does not touch this test's locals.
    registry.registerType(name, LuaEntry{ name, nullptr, [](lua_State *) {}, nullptr });
}
