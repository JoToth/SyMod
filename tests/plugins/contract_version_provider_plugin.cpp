#include <symod/attribute.hpp>
#include <symod/plugin_abi.h>

namespace {
int start() noexcept { return 0; }
int stop() noexcept { return 0; }

constexpr symod::StaticAttributePack<2> attributes{
    {SYMOD_ATTRIBUTE_ABI_VERSION, sizeof(symod::StaticAttributePack<2>)},
    {
        {"symod.plugin.version", SYMOD_ATTRIBUTE_STRING, 0, {.string_value = "2.4.0"}},
        {"symod.contract.version", SYMOD_ATTRIBUTE_STRING, 0, {.string_value = "3.0.0"}},
    },
};

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.contract-version-provider",
    "SyMod contract-version provider test plugin",
    &start,
    &stop,
    nullptr,
    0,
    &attributes.header,
    {2, 4, 0},
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept {
    return &descriptor;
}
