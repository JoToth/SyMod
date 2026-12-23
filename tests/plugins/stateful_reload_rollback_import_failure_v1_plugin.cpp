#include <symod/plugin_abi.h>
#include <symod/state_abi.h>
#include <symod/plugin_compatibility_abi.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace {
std::int32_t state_value{42};

int start() noexcept {
    return setenv("SYMOD_TEST_STATEFUL_ROLLBACK_IMPORT_FAILURE_RESTARTED", "1", 1) == 0 ? 0 : 1;
}

int stop() noexcept { return 0; }

std::size_t state_size() noexcept { return sizeof(state_value); }

int export_state(
    void* destination,
    std::size_t destination_size,
    std::size_t* bytes_written,
    std::uint32_t* state_version) noexcept {
    if (destination == nullptr || bytes_written == nullptr || state_version == nullptr ||
        destination_size != sizeof(state_value)) {
        return 1;
    }
    std::memcpy(destination, &state_value, sizeof(state_value));
    *bytes_written = sizeof(state_value);
    *state_version = 1;
    return 0;
}

int import_state(const void*, std::size_t, std::uint32_t) noexcept {
    (void)setenv("SYMOD_TEST_STATEFUL_ROLLBACK_IMPORT_FAILURE_CALLED", "1", 1);
    return 1;
}

constexpr symod_plugin_state_api state_api{
    SYMOD_PLUGIN_STATE_ABI_VERSION,
    1,
    &state_size,
    &export_state,
    &import_state,
};

int can_transition(symod_plugin_version from, symod_plugin_version to) noexcept {
    return from.major == 1 && from.minor == 0 && from.patch == 0 &&
           to.major == 2 && to.minor == 0 && to.patch == 0;
}
constexpr symod_plugin_compatibility_api compatibility_api{
    SYMOD_PLUGIN_COMPATIBILITY_ABI_VERSION, &can_transition
};

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.stateful-rollback-import-failure",
    "SyMod stateful rollback import-failure original",
    &start,
    &stop,
    nullptr,
    0,
    nullptr,
    {1, 0, 0},
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept { return &descriptor; }
extern "C" const symod_plugin_state_api* symod_plugin_state_entry() noexcept { return &state_api; }

extern "C" const symod_plugin_compatibility_api* symod_plugin_compatibility_entry() noexcept { return &compatibility_api; }
