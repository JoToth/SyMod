#include <symod/plugin_abi.h>

#include <cstdlib>

namespace {
int start() noexcept {
    return std::getenv("SYMOD_TEST_FORCE_ROLLBACK_START_FAILURE") == nullptr ? 0 : 1;
}

int stop() noexcept { return 0; }

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.reload-rollback-failure",
    "SyMod reload rollback-failure test plugin v1",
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
