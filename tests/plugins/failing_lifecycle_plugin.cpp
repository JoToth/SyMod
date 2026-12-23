#include <symod/plugin_abi.h>

namespace {
int start() noexcept { return 1; }
int stop() noexcept { return 1; }

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.failing-lifecycle",
    "SyMod failing lifecycle test plugin",
    &start,
    &stop,
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept {
    return &descriptor;
}
