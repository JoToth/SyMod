#include <symod/plugin_abi.h>

namespace {
int start() noexcept { return 0; }
int stop() noexcept { return 0; }

constexpr symod_plugin_dependency dependencies[]{
    {"symod.test.valid", nullptr, {1u << 31, {0, 0, 0}, {0, 0, 0}}},
};

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.invalid-release-requirement-flags",
    "SyMod invalid release requirement flags test plugin",
    &start,
    &stop,
    dependencies,
    1,
    nullptr,
    {1, 0, 0},
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept { return &descriptor; }
