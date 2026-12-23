#include <symod/attribute.hpp>
#include <symod/plugin_abi.h>

namespace {
int start() noexcept { return 0; }
int stop() noexcept { return 0; }

constexpr symod::StaticAttributePack<1> requirements{
    {SYMOD_ATTRIBUTE_ABI_VERSION, sizeof(symod::StaticAttributePack<1>)},
    {{"symod.dependency.plugin_version.minimum", SYMOD_ATTRIBUTE_STRING, 0, {.string_value = "2.5.0"}}},
};

constexpr symod_plugin_dependency dependencies[]{
    {"symod.test.attributed-unversioned-provider", &requirements.header, {SYMOD_PLUGIN_RELEASE_REQUIREMENT_MINIMUM, {2, 5, 0}, {0, 0, 0}}},
};

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.plugin-version-min-nonmatching-attribute",
    "SyMod minimum plugin-version requirement against an attributed unversioned provider",
    &start,
    &stop,
    dependencies,
    1,
    nullptr,
    {1, 0, 0},
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept {
    return &descriptor;
}
