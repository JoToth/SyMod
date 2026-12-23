#include <symod/attribute.hpp>
#include <symod/plugin_abi.h>

namespace {
int start() noexcept { return 0; }
int stop() noexcept { return 0; }

constexpr symod::StaticAttributePack<1> requirements{
    {SYMOD_ATTRIBUTE_ABI_VERSION, sizeof(symod::StaticAttributePack<1>)},
    {{"symod.dependency.plugin_version.exact", SYMOD_ATTRIBUTE_STRING, 0, {.string_value = "9.9.9"}}},
};

constexpr symod_plugin_dependency dependencies[]{
    {"symod.test.valid", &requirements.header, {SYMOD_PLUGIN_RELEASE_REQUIREMENT_EXACT, {0, 0, 0}, {2, 4, 0}}},
};

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.plugin-version-exact-match",
    "SyMod exact plugin-version matching requirement test plugin",
    &start,
    &stop,
    dependencies,
    1,
    nullptr,
    {1, 0, 0},
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept { return &descriptor; }
