#include <symod/plugin_abi.h>

namespace {
int start() noexcept { return 0; }
int stop() noexcept { return 0; }

constexpr symod_plugin_dependency dependencies[]{{"symod.test.cycle.a", nullptr}};
constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.cycle.b",
    "SyMod dependency cycle fixture B",
    &start,
    &stop,
    dependencies,
    1,
};
} // namespace

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept {
    return &descriptor;
}
