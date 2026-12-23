#include <symod/plugin_abi.h>

namespace {
int start_plugin() { return 0; }
const symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.null-stop-callback",
    "SyMod null stop callback test plugin",
    &start_plugin,
    nullptr,
    nullptr,
    0,
    nullptr,
    {1, 0, 0},
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry(void) { return &descriptor; }
