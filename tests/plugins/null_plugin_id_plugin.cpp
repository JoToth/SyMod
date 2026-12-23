#include <symod/plugin_abi.h>

namespace {
int start_plugin() { return 0; }
int stop_plugin() { return 0; }
const symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    nullptr,
    "SyMod null plugin id test plugin",
    &start_plugin,
    &stop_plugin,
    nullptr,
    0,
    nullptr,
    {1, 0, 0},
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry(void) { return &descriptor; }
