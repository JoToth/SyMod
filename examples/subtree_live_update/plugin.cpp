#include "../context_live_update/context.hpp"
#include <symod/plugin_abi.h>
#include <symod/plugin_compatibility_abi.h>
#include <symod/state_abi.h>
#include <array>
#include <algorithm>
#include <cstring>

namespace {
#if defined(CONFLICT_DEP)
constexpr auto id = "tree.A";
constexpr symod_plugin_dependency dependencies[] = {{"tree.C", nullptr, {}}};
#elif defined(MISSING_DEP)
constexpr auto id = "tree.C";
constexpr symod_plugin_dependency dependencies[] = {{"tree.missing", nullptr, {}}};
#elif NODE == 1
constexpr auto id = "tree.A";
#elif NODE == 2
constexpr auto id = "tree.B";
constexpr symod_plugin_dependency dependencies[] = {{"tree.A", nullptr, {}}};
#else
constexpr auto id = "tree.C";
constexpr symod_plugin_dependency dependencies[] = {{"tree.B", nullptr, {}}};
#endif
constexpr unsigned schema = VERSION;
std::array<std::byte, 8 * schema> state{};
bool running = false;
int start() {
    if constexpr (NODE == 3 && VERSION == 3) return 1;
    running = true; return 0;
}
int stop() { running = false; return 0; }
std::size_t size() { return state.size(); }
int save(void* out, std::size_t n, std::size_t* written, std::uint32_t* version) {
    if (!out || !written || !version || n != size()) return 1;
    std::memcpy(out, state.data(), n); *written = n; *version = schema; return 0;
}
int restore(const void* in, std::size_t n, std::uint32_t version) {
#ifdef FAIL_IMPORT
    return 1;
#endif
#ifdef FAIL_RESTORE
    static unsigned imports = 0;
    if (++imports == 2 || imports == 3) return 1;
#endif
    if (!in || n != size() || version != schema) return 1;
    std::memcpy(state.data(), in, n); return 0;
}
int transition(symod_plugin_version from, symod_plugin_version to) {
    return !from.minor && !from.patch && !to.minor && !to.patch &&
        ((from.major == 1 && to.major == 2) || (from.major == 2 && to.major == 3));
}
constexpr symod_plugin_state_api api{SYMOD_PLUGIN_STATE_ABI_VERSION, schema, size, save, restore};
constexpr symod_plugin_compatibility_api compat{SYMOD_PLUGIN_COMPATIBILITY_ABI_VERSION, transition};
#if NODE == 1 && !defined(CONFLICT_DEP)
constexpr const symod_plugin_dependency* deps = nullptr;
constexpr std::size_t dep_count = 0;
#else
constexpr auto deps = dependencies;
constexpr std::size_t dep_count = 1;
#endif
constexpr symod_plugin_descriptor descriptor{SYMOD_PLUGIN_ABI_VERSION, id, id,
    start, stop, deps, dep_count, nullptr, {VERSION,0,0}};
}
extern "C" const symod_plugin_descriptor* symod_plugin_entry() { return &descriptor; }
extern "C" const symod_plugin_state_api* symod_plugin_state_entry() { return &api; }
extern "C" const symod_plugin_compatibility_api* symod_plugin_compatibility_entry() { return &compat; }
extern "C" ContextResult tree_process(unsigned input) {
    auto count = get_field(state.data());
    auto sum = schema >= 2 ? get_field(state.data() + 8) : 0;
    auto maximum = schema >= 3 ? get_field(state.data() + 16) : 0;
    if (running) {
        ++count; put_field(state.data(), count);
        if constexpr (schema >= 2) { sum += input; put_field(state.data() + 8, sum); }
        if constexpr (schema >= 3) { maximum = std::max(maximum, std::uint64_t{input}); put_field(state.data() + 16, maximum); }
    }
    return {count, sum, maximum, schema};
}
