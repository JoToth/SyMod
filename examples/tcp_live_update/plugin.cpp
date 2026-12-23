#include "service.hpp"
#include <symod/plugin_abi.h>
#include <symod/plugin_compatibility_abi.h>
#include <symod/state_abi.h>
#include <cstdint>
#include <cstring>

namespace {
int start() { return 0; }
int stop() { return 0; }
#ifdef SERVER_PLUGIN
constexpr const char* id = "symod.example.tcp-server";
std::uint64_t handled = 0;
std::size_t state_size() { return sizeof(handled); }
int export_state(void* out, std::size_t size, std::size_t* written, std::uint32_t* schema) {
    if (!out || !written || !schema || size != sizeof(handled)) return 1;
    std::memcpy(out, &handled, size); *written = size; *schema = 1; return 0;
}
int import_state(const void* in, std::size_t size, std::uint32_t schema) {
    if (!in || size != sizeof(handled) || schema != 1) return 1;
    std::memcpy(&handled, in, size); return 0;
}
int transition(symod_plugin_version from, symod_plugin_version to) {
    return from.major == 1 && from.minor == 0 && from.patch == 0 &&
           to.major == 2 && to.minor == 0 && to.patch == 0;
}
constexpr symod_plugin_state_api state_api{SYMOD_PLUGIN_STATE_ABI_VERSION, 1,
    &state_size, &export_state, &import_state};
constexpr symod_plugin_compatibility_api compatibility{SYMOD_PLUGIN_COMPATIBILITY_ABI_VERSION, &transition};
#else
constexpr const char* id = "symod.example.tcp-client";
#endif
constexpr symod_plugin_descriptor descriptor{SYMOD_PLUGIN_ABI_VERSION, id, "TCP live update demo",
    &start, &stop, nullptr, 0, nullptr, {DEMO_VERSION, 0, 0}};
}
extern "C" const symod_plugin_descriptor* symod_plugin_entry() { return &descriptor; }
#ifdef SERVER_PLUGIN
extern "C" const symod_plugin_state_api* symod_plugin_state_entry() { return &state_api; }
extern "C" const symod_plugin_compatibility_api* symod_plugin_compatibility_entry() { return &compatibility; }
extern "C" const char* symod_tcp_reply(const char* request) {
    if (!request) return "ERROR";
    if (std::strcmp(request, "BIMM") == 0) { ++handled; return DEMO_VERSION == 1 ? "BAMM" : "BAMMv2"; }
    if (std::strcmp(request, "PING") == 0) { ++handled; return DEMO_VERSION == 1 ? "PONG" : "PONGv2"; }
    return "ERROR";
}
#else
extern "C" const char* symod_tcp_request(std::size_t index) {
    // The host sends UPDATE as a control frame after these requests.
    static constexpr const char* requests[] = {"BIMM", "PING"};
    return index < 2 ? requests[index] : nullptr;
}
#endif
