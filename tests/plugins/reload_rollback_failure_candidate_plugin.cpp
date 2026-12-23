#include <symod/plugin_abi.h>

#include <cstdlib>

namespace {
int start() noexcept {
    (void)setenv("SYMOD_TEST_FORCE_ROLLBACK_START_FAILURE", "1", 1);
    return 1;
}

int stop() noexcept { return 0; }

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.reload-rollback-failure",
    "SyMod reload rollback-failure candidate plugin",
    &start,
    &stop,
    nullptr,
    0,
    nullptr,
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept {
    return &descriptor;
}
