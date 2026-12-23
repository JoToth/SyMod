#include <symod/attribute.hpp>
#include <symod/plugin_abi.h>

namespace {
int start() noexcept { return 0; }
int stop() noexcept { return 0; }

constexpr symod::StaticAttributePack<1> attributes{
    {SYMOD_ATTRIBUTE_ABI_VERSION, sizeof(symod::StaticAttributePack<1>)},
    {{"symod.test.capability", SYMOD_ATTRIBUTE_STRING, 0, {.string_value = "present"}}},
};

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.attributed-unversioned-provider",
    "SyMod attributed provider without a plugin version",
    &start,
    &stop,
    nullptr,
    0,
    &attributes.header,
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept {
    return &descriptor;
}
