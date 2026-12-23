#include <symod/plugin_abi.h>
#include <symod/plugin_compatibility_abi.h>

namespace {
int start() noexcept { return 0; }
int stop() noexcept { return 0; }
int can_transition(symod_plugin_version, symod_plugin_version) noexcept { return 1; }

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.invalid-compatibility-api",
    "SyMod invalid compatibility API test plugin",
    &start,
    &stop,
    nullptr,
    0,
    nullptr,
    {1, 0, 0},
};

constexpr symod_plugin_compatibility_api compatibility_api{
    SYMOD_PLUGIN_COMPATIBILITY_ABI_VERSION + 1,
    &can_transition,
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept {
    return &descriptor;
}

extern "C" const symod_plugin_compatibility_api* symod_plugin_compatibility_entry() noexcept {
    return &compatibility_api;
}
