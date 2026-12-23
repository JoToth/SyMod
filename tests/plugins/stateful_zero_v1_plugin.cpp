#include <symod/plugin_abi.h>
#include <symod/state_abi.h>

#include <cstddef>
#include <cstdint>

namespace {
int start() noexcept { return 0; }
int stop() noexcept { return 0; }
std::size_t state_size() noexcept { return 0; }

int export_state(
    void*,
    std::size_t destination_size,
    std::size_t* bytes_written,
    std::uint32_t* state_version) noexcept {
    if (destination_size != 0 || bytes_written == nullptr || state_version == nullptr) {
        return 1;
    }
    *bytes_written = 0;
    *state_version = 1;
    return 0;
}

int import_state(const void*, std::size_t, std::uint32_t) noexcept { return 1; }

constexpr symod_plugin_state_api state_api{
    SYMOD_PLUGIN_STATE_ABI_VERSION,
    1,
    &state_size,
    &export_state,
    &import_state,
};

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.stateful-zero",
    "SyMod zero-size state plugin v1",
    &start,
    &stop,
    nullptr,
    0,
    nullptr,
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept { return &descriptor; }
extern "C" const symod_plugin_state_api* symod_plugin_state_entry() noexcept { return &state_api; }
