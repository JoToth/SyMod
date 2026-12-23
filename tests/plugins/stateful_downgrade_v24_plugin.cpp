#include <symod/plugin_abi.h>
#include <symod/state_abi.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace {
std::int32_t state_value{};
int start() noexcept { return 0; }
int stop() noexcept { return 0; }
std::size_t state_size() noexcept { return sizeof(state_value); }
int export_state(void* destination, std::size_t destination_size, std::size_t* bytes_written, std::uint32_t* state_version) noexcept {
    if (!destination || !bytes_written || !state_version || destination_size != sizeof(state_value)) return 1;
    std::memcpy(destination, &state_value, sizeof(state_value));
    *bytes_written = sizeof(state_value);
    *state_version = 2;
    return 0;
}
int import_state(const void* source, std::size_t source_size, std::uint32_t state_version) noexcept {
    if (::getenv("SYMOD_TEST_DOWNGRADE_V24_FAIL_IMPORT") != nullptr) return 1;
    if (!source || source_size != sizeof(state_value) || state_version != 2) return 1;
    std::memcpy(&state_value, source, sizeof(state_value));
    (void)::setenv("SYMOD_TEST_DOWNGRADE_V24_IMPORTED", "1", 1);
    return 0;
}
constexpr symod_plugin_state_api state_api{SYMOD_PLUGIN_STATE_ABI_VERSION, 2, &state_size, &export_state, &import_state};
constexpr symod_plugin_descriptor descriptor{SYMOD_PLUGIN_ABI_VERSION, "symod.test.stateful-downgrade", "SyMod stateful downgrade v2.4", &start, &stop, nullptr, 0, nullptr, {2,4,0}};
}
extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept { return &descriptor; }
extern "C" const symod_plugin_state_api* symod_plugin_state_entry() noexcept { return &state_api; }
