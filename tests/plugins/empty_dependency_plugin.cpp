#include <symod/plugin_abi.h>

namespace {
int start_plugin() { return 0; }
int stop_plugin() { return 0; }
const symod_plugin_dependency dependencies[] = {{"", nullptr}};
const symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.empty-dependency",
    "SyMod empty dependency test plugin",
    &start_plugin,
    &stop_plugin,
    dependencies,
    1,
};
} // namespace

extern "C" const symod_plugin_descriptor* symod_plugin_entry(void) {
    return &descriptor;
}
