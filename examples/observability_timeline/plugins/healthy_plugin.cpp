#include <symod/plugin_abi.h>

namespace {
int start() noexcept { return 0; }
int stop() noexcept { return 0; }

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.example.healthy",
    "SyMod observability healthy example plugin",
    &start,
    &stop,
    nullptr,
    0,
    nullptr,
    {1, 0, 0},
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept {
    return &descriptor;
}
