#include "context.hpp"
#include <symod/plugin_abi.h>
#include <symod/plugin_compatibility_abi.h>
#include <symod/state_abi.h>
#include <algorithm>
#include <array>
#include <cstring>

namespace {
constexpr unsigned schema = DEMO_VERSION;
std::array<std::byte, 8 * schema> state{};
bool running = false;
int start() {
    if constexpr (DEMO_VERSION == 3) return 1;
    running = true;
    return 0;
}
int stop() { running = false; return 0; }
std::size_t state_size() { return state.size(); }
int export_state(void* out, std::size_t size, std::size_t* written, std::uint32_t* version) {
    if (!out || !written || !version || size != state.size()) return 1;
    std::memcpy(out, state.data(), size);
    *written = size; *version = schema;
    return 0;
}
int import_state(const void* in, std::size_t size, std::uint32_t version) {
    if (!in || size != state.size() || version != schema) return 1;
    std::memcpy(state.data(), in, size);
    return 0;
}
int transition(symod_plugin_version from, symod_plugin_version to) {
    return !from.minor && !from.patch && !to.minor && !to.patch &&
        ((from.major == 1 && to.major == 2) ||
         (from.major == 2 && (to.major == 3 || to.major == 1)));
}
constexpr symod_plugin_state_api api{SYMOD_PLUGIN_STATE_ABI_VERSION, schema,
    &state_size, &export_state, &import_state};
constexpr symod_plugin_compatibility_api compatibility{SYMOD_PLUGIN_COMPATIBILITY_ABI_VERSION, &transition};
constexpr symod_plugin_descriptor descriptor{SYMOD_PLUGIN_ABI_VERSION, "symod.example.context",
    "Context evolution demo", &start, &stop, nullptr, 0, nullptr, {DEMO_VERSION, 0, 0}};
}
extern "C" const symod_plugin_descriptor* symod_plugin_entry() { return &descriptor; }
extern "C" const symod_plugin_state_api* symod_plugin_state_entry() { return &api; }
extern "C" const symod_plugin_compatibility_api* symod_plugin_compatibility_entry() { return &compatibility; }
extern "C" ContextResult symod_context_process(unsigned input) {
    auto count = get_field(state.data());
    auto sum = schema >= 2 ? get_field(state.data() + 8) : 0;
    auto maximum = schema >= 3 ? get_field(state.data() + 16) : 0;
    if (running) {
        ++count;
        if constexpr (schema >= 2) sum += input;
        if constexpr (schema >= 3) maximum = std::max(maximum, std::uint64_t{input});
        put_field(state.data(), count);
        if constexpr (schema >= 2) put_field(state.data() + 8, sum);
        if constexpr (schema >= 3) put_field(state.data() + 16, maximum);
    }
    return {count, sum, maximum, schema};
}
