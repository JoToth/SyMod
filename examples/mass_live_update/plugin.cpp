#include "../context_live_update/context.hpp"
#include "audit.hpp"
#include <symod/plugin_abi.h>
#include <symod/plugin_compatibility_abi.h>
#include <symod/state_abi.h>
#include <array>
#include <cstring>
#include <cstdio>
#include <cerrno>
#include <cstdlib>
#include <unistd.h>

namespace {
std::array<std::byte, 8 * VERSION> state{};
bool running = false;
bool audit_start(bool success) {
    const char* text = std::getenv("SYMOD_MASS_AUDIT_FD");
    if (!text || !*text) return false;
    char* end = nullptr;
    const long fd = std::strtol(text, &end, 10);
    if (*end || fd < 0 || fd > 2147483647L) return false;
    MassStartEvent event{};
    static_assert(sizeof(NODE_ID) <= sizeof(event.id));
    std::memcpy(event.id, NODE_ID, sizeof(NODE_ID));
    event.version = VERSION;
    event.success = success;
    ssize_t written;
    do { written = ::write(static_cast<int>(fd), &event, sizeof(event)); }
    while (written < 0 && errno == EINTR);
    return written == sizeof(event);
}
int start() {
#ifdef FAIL_START
    if (!audit_start(false)) return 2;
    return 1;
#else
    if constexpr (VERSION == 3) {
        if (!audit_start(true)) return 2;
    }
    running = true;
    return 0;
#endif
}
int stop() { running = false; return 0; }
std::size_t size() { return state.size(); }
int save(void* out, std::size_t n, std::size_t* written, std::uint32_t* schema) {
    if (!out || !written || !schema || n != size()) return 1;
    std::memcpy(out, state.data(), n); *written = n; *schema = VERSION; return 0;
}
int restore(const void* in, std::size_t n, std::uint32_t schema) {
    if (!in || n != size() || schema != VERSION) return 1;
    std::memcpy(state.data(), in, n); return 0;
}
int transition(symod_plugin_version from, symod_plugin_version to) {
    return !from.minor && !from.patch && !to.minor && !to.patch &&
        ((from.major == 1 && to.major == 2) || (from.major == 2 && to.major == 3));
}
constexpr symod_plugin_state_api api{SYMOD_PLUGIN_STATE_ABI_VERSION, VERSION, size, save, restore};
constexpr symod_plugin_compatibility_api compat{SYMOD_PLUGIN_COMPATIBILITY_ABI_VERSION, transition};
constexpr symod_plugin_descriptor descriptor{SYMOD_PLUGIN_ABI_VERSION, NODE_ID, NODE_ID,
    start, stop, nullptr, 0, nullptr, {VERSION,0,0}};
}
extern "C" const symod_plugin_descriptor* symod_plugin_entry() { return &descriptor; }
extern "C" const symod_plugin_state_api* symod_plugin_state_entry() { return &api; }
extern "C" const symod_plugin_compatibility_api* symod_plugin_compatibility_entry() { return &compat; }
// A read-only probe lets the host compare snapshots without changing them.
extern "C" ContextResult mass_peek() {
    return {get_field(state.data()), VERSION >= 2 ? get_field(state.data() + 8) : 0,
        VERSION >= 3 ? get_field(state.data() + 16) : 0, VERSION};
}
extern "C" ContextResult mass_process(unsigned input) {
    if (running) {
        put_field(state.data(), get_field(state.data()) + 1);
#if VERSION >= 2
        put_field(state.data() + 8, get_field(state.data() + 8) + input);
#endif
#if VERSION >= 3
        put_field(state.data() + 16, input);
#endif
    }
    return mass_peek();
}
