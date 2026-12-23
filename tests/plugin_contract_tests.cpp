#include "coverage_process_exit.hpp"
#include <catch2/catch_test_macros.hpp>
#include <symod/plugin.hpp>
#include <symod/plugin_manager.hpp>
#include <symod/attribute.hpp>
#include <symod/plugin_abi.h>
#include <symod/plugin_compatibility_abi.h>

#include <concepts>
#include <cstdint>
#include <cstdlib>
#include <sys/wait.h>
#include <unistd.h>

TEST_CASE("host accepts a plugin with the supported ABI and exposes its metadata") {
    const auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);

    REQUIRE(plugin.metadata().abi_version == SYMOD_PLUGIN_ABI_VERSION);
    REQUIRE(plugin.metadata().id == "symod.test.valid");
    REQUIRE(plugin.metadata().name == "SyMod valid test plugin");
}

TEST_CASE("plugin descriptor exposes a first-class release version distinct from ABI and state schema versions") {
    static_assert(!std::same_as<symod::PluginVersion, std::uint32_t>);
    static_assert(SYMOD_PLUGIN_ABI_VERSION == 1);

    const auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);

    CHECK(plugin.metadata().release_version == symod::PluginVersion{2, 4, 0});
    CHECK(plugin.metadata().abi_version == SYMOD_PLUGIN_ABI_VERSION);
}

TEST_CASE("plugin release compatibility callback decides directed upgrade and downgrade transitions") {
    static_assert(SYMOD_PLUGIN_COMPATIBILITY_ABI_VERSION == 1);

    const auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);

    CHECK(plugin.supports_release_transition({2, 3, 0}, {2, 4, 0}));
    CHECK(plugin.supports_release_transition({2, 4, 0}, {2, 3, 0}));
    CHECK(plugin.supports_release_transition({2, 4, 0}, {2, 5, 0}));
    CHECK_FALSE(plugin.supports_release_transition({2, 5, 0}, {2, 4, 0}));
    CHECK_FALSE(plugin.supports_release_transition({2, 4, 0}, {2, 1, 0}));
}

TEST_CASE("plugin without a release compatibility API reports no supported release transition") {
    const auto plugin = symod::Plugin::load(SYMOD_DEPENDENT_PLUGIN_PATH);
    CHECK_FALSE(plugin.supports_release_transition({1, 0, 0}, {1, 1, 0}));
}

TEST_CASE("host rejects a plugin with an unsupported release compatibility ABI") {
    REQUIRE_THROWS_AS(
        symod::Plugin::load(SYMOD_INVALID_COMPATIBILITY_API_PLUGIN_PATH),
        symod::PluginContractError);
}

TEST_CASE("host contains exceptions escaping the release compatibility callback") {
    const pid_t child = ::fork();
    REQUIRE(child >= 0);

    if (child == 0) {
        try {
            const auto plugin = symod::Plugin::load(SYMOD_THROWING_COMPATIBILITY_PLUGIN_PATH);
            (void)plugin.supports_release_transition({2, 3, 0}, {2, 4, 0});
            test_process_exit(2);
        } catch (const symod::PluginLifecycleError&) {
            test_process_exit(0);
        } catch (...) {
            test_process_exit(3);
        }
    }

    int status{};
    REQUIRE(::waitpid(child, &status, 0) == child);
    REQUIRE(WIFEXITED(status));
    CHECK(WEXITSTATUS(status) == 0);
}

TEST_CASE("host rejects a shared object without the SyMod plugin entry point") {
    REQUIRE_THROWS_AS(
        symod::Plugin::load(SYMOD_INVALID_PLUGIN_PATH),
        symod::PluginContractError);
}

TEST_CASE("host rejects a plugin with an unsupported ABI version") {
    REQUIRE_THROWS_AS(
        symod::Plugin::load(SYMOD_INCOMPATIBLE_PLUGIN_PATH),
        symod::PluginContractError);
}

TEST_CASE("host exposes a plugin dependency list through metadata") {
    const auto plugin = symod::Plugin::load(SYMOD_DEPENDENT_PLUGIN_PATH);

    REQUIRE(plugin.metadata().dependencies.size() == 1);
    CHECK(plugin.metadata().dependencies[0].id == "symod.test.valid");
}

TEST_CASE("host rejects an empty dependency id") {
    REQUIRE_THROWS_AS(
        symod::Plugin::load(SYMOD_EMPTY_DEPENDENCY_PLUGIN_PATH),
        symod::PluginContractError);
}


TEST_CASE("host rejects a null dependency array when dependency count is nonzero") {
    REQUIRE_THROWS_AS(
        symod::Plugin::load(SYMOD_NULL_DEPENDENCY_ARRAY_PLUGIN_PATH),
        symod::PluginContractError);
}

TEST_CASE("host rejects a null dependency entry") {
    REQUIRE_THROWS_AS(
        symod::Plugin::load(SYMOD_NULL_DEPENDENCY_ENTRY_PLUGIN_PATH),
        symod::PluginContractError);
}

TEST_CASE("host rejects duplicate dependency ids") {
    REQUIRE_THROWS_AS(
        symod::Plugin::load(SYMOD_DUPLICATE_DEPENDENCY_PLUGIN_PATH),
        symod::PluginContractError);
}

TEST_CASE("host exposes a dependency requirement attribute pack through metadata") {
    const auto plugin = symod::Plugin::load(SYMOD_DEPENDENT_PLUGIN_PATH);

    REQUIRE(plugin.metadata().dependencies.size() == 1);
    const auto& dependency = plugin.metadata().dependencies[0];
    REQUIRE(dependency.requirements != nullptr);
    CHECK(symod::attribute_count(*dependency.requirements) == 1);
    CHECK(dependency.release_requirement.flags == SYMOD_PLUGIN_RELEASE_REQUIREMENT_MINIMUM);
    CHECK(dependency.release_requirement.minimum.major == 2);
    CHECK(dependency.release_requirement.minimum.minor == 4);
    CHECK(dependency.release_requirement.minimum.patch == 0);
}

TEST_CASE("host rejects a dependency requirement pack with an unsupported attribute ABI") {
    REQUIRE_THROWS_AS(
        symod::Plugin::load(SYMOD_INVALID_REQUIREMENT_ABI_PLUGIN_PATH),
        symod::PluginContractError);
}

TEST_CASE("host rejects a dependency requirement pack with an invalid byte size") {
    REQUIRE_THROWS_AS(
        symod::Plugin::load(SYMOD_INVALID_REQUIREMENT_SIZE_PLUGIN_PATH),
        symod::PluginContractError);
}

TEST_CASE("host rejects unknown dependency release requirement flags") {
    REQUIRE_THROWS_AS(
        symod::Plugin::load(SYMOD_INVALID_RELEASE_REQUIREMENT_FLAGS_PLUGIN_PATH),
        symod::PluginContractError);
}

TEST_CASE("plugin manager rejects a null plugin descriptor without committing partial state") {
    symod::PluginManager manager;

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_NULL_DESCRIPTOR_PLUGIN_PATH),
        symod::PluginContractError);

    CHECK_FALSE(manager.try_acquire_call("symod.test.null-descriptor").has_value());
    CHECK_FALSE(manager.try_acquire_plugin("symod.test.null-descriptor").has_value());
}

TEST_CASE("plugin manager rejects descriptors with missing mandatory lifecycle callbacks without committing partial state") {
    symod::PluginManager manager;

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_NULL_START_CALLBACK_PLUGIN_PATH),
        symod::PluginContractError);
    REQUIRE_THROWS_AS(
        manager.load(SYMOD_NULL_STOP_CALLBACK_PLUGIN_PATH),
        symod::PluginContractError);

    CHECK_FALSE(manager.try_acquire_plugin("symod.test.null-start-callback").has_value());
    CHECK_FALSE(manager.try_acquire_plugin("symod.test.null-stop-callback").has_value());
}

TEST_CASE("plugin manager rejects invalid plugin identity metadata without committing partial state") {
    symod::PluginManager manager;

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_NULL_PLUGIN_ID_PLUGIN_PATH),
        symod::PluginContractError);
    REQUIRE_THROWS_AS(
        manager.load(SYMOD_EMPTY_PLUGIN_ID_PLUGIN_PATH),
        symod::PluginContractError);
    REQUIRE_THROWS_AS(
        manager.load(SYMOD_NULL_PLUGIN_NAME_PLUGIN_PATH),
        symod::PluginContractError);

    CHECK_FALSE(manager.try_acquire_plugin("").has_value());
    CHECK_FALSE(manager.try_acquire_plugin("symod.test.null-plugin-name").has_value());
}
