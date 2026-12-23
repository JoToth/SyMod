#include <symod/plugin_manager.hpp>
#include "plugin_manager_test_access.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <future>
#include <optional>

TEST_CASE("plugin call handle keeps a looked-up plugin alive across concurrent unload") {
    using namespace std::chrono_literals;

    symod::PluginManager manager;
    manager.load(SYMOD_VALID_PLUGIN_PATH);

    std::optional<symod::PluginCallHandle> handle{
        manager.try_acquire_plugin("symod.test.valid")};
    REQUIRE(handle.has_value());
    REQUIRE(handle->get() != nullptr);
    CHECK((*handle)->metadata().id == std::string_view{"symod.test.valid"});

    auto unload = std::async(std::launch::async, [&manager] {
        manager.unload("symod.test.valid");
        return true;
    });

    const auto before_release = unload.wait_for(50ms);
    CHECK(before_release == std::future_status::timeout);
    CHECK((*handle)->metadata().id == std::string_view{"symod.test.valid"});

    handle.reset();

    CHECK(unload.get());
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == nullptr);
    CHECK_FALSE(manager.try_acquire_plugin("symod.test.valid").has_value());
}
