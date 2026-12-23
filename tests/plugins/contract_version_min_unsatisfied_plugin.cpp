#include <symod/attribute.hpp>
#include <symod/plugin_abi.h>

namespace {
int start() noexcept { return 0; }
int stop() noexcept { return 0; }

constexpr symod::StaticAttributePack<1> requirements{
    {SYMOD_ATTRIBUTE_ABI_VERSION, sizeof(symod::StaticAttributePack<1>)},
    {{"symod.dependency.contract_version.minimum", SYMOD_ATTRIBUTE_STRING, 0, {.string_value = "3.1.0"}}},
};

constexpr symod_plugin_dependency dependencies[]{
    {"symod.test.contract-version-provider", &requirements.header},
};

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.contract-version-min-unsatisfied",
    "SyMod minimum contract-version requirement test plugin",
    &start,
    &stop,
    dependencies,
    1,
    nullptr,
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept {
    return &descriptor;
}
