#include <symod/plugin_abi.h>

namespace {
int start_plugin() { return 0; }
int stop_plugin() { return 0; }
const symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.null-dependency-array",
    "SyMod null dependency array test plugin",
    &start_plugin,
    &stop_plugin,
    nullptr,
    1,
};
} // namespace

extern "C" const symod_plugin_descriptor* symod_plugin_entry(void) {
    return &descriptor;
}
