#include <symod/plugin_abi.h>
#include <symod/state_abi.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
std::int32_t state_value{};

int start() noexcept {
    char buffer[32]{};
    const int written = std::snprintf(buffer, sizeof(buffer), "%d", static_cast<int>(state_value));
    if (written <= 0 || static_cast<std::size_t>(written) >= sizeof(buffer)) {
        return 1;
    }
    return ::setenv("SYMOD_TEST_STATEFUL_RELOAD_IMPORTED_VALUE", buffer, 1) == 0 ? 0 : 1;
}

int stop() noexcept { return 0; }

std::size_t state_size() noexcept { return sizeof(state_value); }

int export_state(void*, std::size_t, std::size_t*, std::uint32_t*) noexcept { return 1; }

int import_state(const void* source, std::size_t source_size, std::uint32_t state_version) noexcept {
    if (source == nullptr || source_size != sizeof(state_value) || state_version != 1) {
        return 1;
    }
    std::memcpy(&state_value, source, sizeof(state_value));
    return 0;
}

constexpr symod_plugin_state_api state_api{
    SYMOD_PLUGIN_STATE_ABI_VERSION,
    1,
    &state_size,
    &export_state,
    &import_state,
};

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.stateful-reload",
    "SyMod stateful reload test plugin v2",
    &start,
    &stop,
    nullptr,
    0,
    nullptr,
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept { return &descriptor; }
extern "C" const symod_plugin_state_api* symod_plugin_state_entry() noexcept { return &state_api; }
