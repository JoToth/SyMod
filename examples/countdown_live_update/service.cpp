#include "service.hpp"
#include <symod/plugin_abi.h>
#include <symod/plugin_compatibility_abi.h>
#include <symod/state_abi.h>
#include <cstddef>
#include <cstring>

namespace {
std::int64_t value = 0;
bool running = false;
constexpr int increment = DEMO_VERSION == 4 ? -1 : DEMO_VERSION;
int start() {
    if constexpr (DEMO_VERSION == 3) return 1;
    running = true;
    return 0;
}
int stop() { running = false; return 0; }
std::size_t state_size() { return sizeof(value); }
int export_state(void* out, std::size_t size, std::size_t* written, std::uint32_t* schema) {
    if (!out || !written || !schema || size != sizeof(value)) return 1;
    std::memcpy(out, &value, size);
    *written = size;
    *schema = 1;
    return 0;
}
int import_state(const void* in, std::size_t size, std::uint32_t schema) {
    if (!in || size != sizeof(value) || schema != 1) return 1;
    std::memcpy(&value, in, size);
    return 0;
}
int transition(symod_plugin_version from, symod_plugin_version to) {
    if (from.minor || from.patch || to.minor || to.patch) return 0;
    return (from.major == 1 && to.major == 2) ||
           (from.major == 2 && (to.major == 3 || to.major == 4));
}
constexpr symod_plugin_state_api state_api{SYMOD_PLUGIN_STATE_ABI_VERSION, 1,
    &state_size, &export_state, &import_state};
constexpr symod_plugin_compatibility_api compatibility{SYMOD_PLUGIN_COMPATIBILITY_ABI_VERSION, &transition};
constexpr symod_plugin_descriptor descriptor{SYMOD_PLUGIN_ABI_VERSION, "symod.example.counter",
    "Live counter", &start, &stop, nullptr, 0, nullptr, {DEMO_VERSION, 0, 0}};
}
extern "C" const symod_plugin_descriptor* symod_plugin_entry() { return &descriptor; }
extern "C" const symod_plugin_state_api* symod_plugin_state_entry() { return &state_api; }
extern "C" const symod_plugin_compatibility_api* symod_plugin_compatibility_entry() { return &compatibility; }
extern "C" CounterStep symod_counter_tick() {
    if (running) {
        value += increment;
        if (value < 0) value = 0;
    }
    return {value, increment};
}
