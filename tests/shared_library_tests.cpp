#include <catch2/catch_test_macros.hpp>
#include <symod/shared_library.hpp>

#include <utility>

TEST_CASE("host can load a valid SyMod plugin") {
    const auto plugin = symod::SharedLibrary::load(SYMOD_VALID_PLUGIN_PATH);
    REQUIRE(plugin.has_symbol("symod_plugin_entry"));
}

TEST_CASE("loading a missing plugin fails in a controlled way") {
    REQUIRE_THROWS_AS(
        symod::SharedLibrary::load("/definitely/missing/symod-plugin.so"),
        symod::LoadError);
}

TEST_CASE("a shared object without the SyMod entry point is detectable") {
    const auto plugin = symod::SharedLibrary::load(SYMOD_INVALID_PLUGIN_PATH);
    REQUIRE_FALSE(plugin.has_symbol("symod_plugin_entry"));
}

TEST_CASE("a loaded library transfers ownership when move constructed") {
    auto source = symod::SharedLibrary::load(SYMOD_VALID_PLUGIN_PATH);
    auto target = std::move(source);
    REQUIRE(target.has_symbol("symod_plugin_entry"));
}

TEST_CASE("move assignment releases the previous library and transfers ownership") {
    auto source = symod::SharedLibrary::load(SYMOD_VALID_PLUGIN_PATH);
    auto target = symod::SharedLibrary::load(SYMOD_INVALID_PLUGIN_PATH);
    target = std::move(source);
    REQUIRE(target.has_symbol("symod_plugin_entry"));
}

TEST_CASE("self move assignment preserves the loaded library") {
    auto plugin = symod::SharedLibrary::load(SYMOD_VALID_PLUGIN_PATH);
    auto& alias = plugin;
    plugin = std::move(alias);
    REQUIRE(plugin.has_symbol("symod_plugin_entry"));
}
