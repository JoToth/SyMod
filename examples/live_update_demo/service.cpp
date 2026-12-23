#include "service.hpp"
#include <symod/plugin_abi.h>
#include <symod/plugin_compatibility_abi.h>
#include <symod/state_abi.h>
#include <cstddef>
#include <cstring>
#include <atomic>

namespace {
std::atomic<std::uint64_t> processed{0};
bool running = false;
int start() {
    if constexpr (DEMO_VERSION == 3) return 1;
    running = true;
    return 0;
}
int stop() { running = false; return 0; }
std::size_t state_size() { return sizeof(std::uint64_t); }
int export_state(void* out, std::size_t size, std::size_t* written, std::uint32_t* schema) {
    if (!out || !written || !schema || size != state_size()) return 1;
    const auto value = processed.load();
    std::memcpy(out, &value, size);
    *written = size;
    *schema = 1;
    return 0;
}
int import_state(const void* in, std::size_t size, std::uint32_t schema) {
    if (!in || size != state_size() || schema != 1) return 1;
    std::uint64_t value;
    std::memcpy(&value, in, size);
    processed.store(value);
    return 0;
}
int transition(symod_plugin_version from, symod_plugin_version to) {
    return from.minor == 0 && from.patch == 0 && to.minor == 0 && to.patch == 0 &&
           from.major >= 1 && from.major < 3 && to.major == from.major + 1;
}
constexpr symod_plugin_state_api state_api{SYMOD_PLUGIN_STATE_ABI_VERSION, 1,
    &state_size, &export_state, &import_state};
constexpr symod_plugin_compatibility_api compatibility{SYMOD_PLUGIN_COMPATIBILITY_ABI_VERSION, &transition};
constexpr symod_plugin_descriptor descriptor{SYMOD_PLUGIN_ABI_VERSION, "symod.example.live-service",
    "Live update demo service", &start, &stop, nullptr, 0, nullptr, {DEMO_VERSION, 0, 0}};
}
extern "C" const symod_plugin_descriptor* symod_plugin_entry() { return &descriptor; }
extern "C" const symod_plugin_state_api* symod_plugin_state_entry() { return &state_api; }
extern "C" const symod_plugin_compatibility_api* symod_plugin_compatibility_entry() { return &compatibility; }
// Calls may run concurrently. The manager drains handles before changing lifecycle state.
extern "C" DemoResult symod_demo_process(int input) {
    if (!running) return {processed, 0};
    const auto sequence = processed.fetch_add(1) + 1;
    return {sequence, input * (DEMO_VERSION == 1 ? 2 : 3)};
}
