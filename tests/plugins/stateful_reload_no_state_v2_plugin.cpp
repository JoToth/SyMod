#include <symod/plugin_abi.h>

namespace {
int start() noexcept { return 0; }
int stop() noexcept { return 0; }

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.stateful-reload",
    "SyMod stateful reload test plugin without state API",
    &start,
    &stop,
    nullptr,
    0,
    nullptr,
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept { return &descriptor; }
