#include <symod/plugin_abi.h>

namespace {
constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION + 1,
    "symod.test.incompatible",
    "SyMod incompatible test plugin",
    nullptr,
    nullptr,
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept {
    return &descriptor;
}
