#include <symod/plugin_abi.h>
#include <symod/state_abi.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>

namespace {
int start() noexcept { return 0; }
int stop() noexcept { return 0; }

std::size_t state_size() noexcept { return sizeof(std::int32_t); }

int export_state(void*, std::size_t, std::size_t*, std::uint32_t*) noexcept { return 1; }

int import_state(const void*, std::size_t, std::uint32_t) noexcept {
    (void)::setenv("SYMOD_TEST_STATEFUL_SCHEMA_IMPORT_CALLED", "1", 1);
    return 0;
}

constexpr symod_plugin_state_api state_api{
    SYMOD_PLUGIN_STATE_ABI_VERSION,
    2,
    &state_size,
    &export_state,
    &import_state,
};

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.stateful-reload",
    "SyMod stateful reload schema v2 test plugin",
    &start,
    &stop,
    nullptr,
    0,
    nullptr,
    {2, 0, 0},
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept { return &descriptor; }
extern "C" const symod_plugin_state_api* symod_plugin_state_entry() noexcept { return &state_api; }
