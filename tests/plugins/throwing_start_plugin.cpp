#include <symod/plugin_abi.h>

#include <stdexcept>

namespace {
int start() {
    throw std::runtime_error{"throwing start callback"};
}

int stop() noexcept { return 0; }

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.throwing-start",
    "SyMod throwing start callback test plugin",
    &start,
    &stop,
    nullptr,
    0,
    nullptr,
    symod_plugin_version{1, 0, 0},
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept {
    return &descriptor;
}
