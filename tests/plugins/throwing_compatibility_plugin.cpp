#include <symod/plugin_abi.h>
#include <symod/plugin_compatibility_abi.h>

#include <stdexcept>

namespace {
int start() noexcept { return 0; }
int stop() noexcept { return 0; }

int can_transition(symod_plugin_version, symod_plugin_version) {
    throw std::runtime_error{"throwing compatibility callback"};
}

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.throwing-compatibility",
    "SyMod throwing compatibility callback test plugin",
    &start,
    &stop,
    nullptr,
    0,
    nullptr,
    symod_plugin_version{2, 4, 0},
};

constexpr symod_plugin_compatibility_api compatibility_api{
    SYMOD_PLUGIN_COMPATIBILITY_ABI_VERSION,
    &can_transition,
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept {
    return &descriptor;
}

extern "C" const symod_plugin_compatibility_api* symod_plugin_compatibility_entry() noexcept {
    return &compatibility_api;
}
