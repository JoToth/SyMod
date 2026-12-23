#include <symod/plugin_abi.h>

#include <cstdio>
#include <cstdlib>

namespace {
int start() noexcept {
    const char* path = std::getenv("SYMOD_TEST_STARTUP_LOG");
    if (path == nullptr) return 0;
    FILE* file = std::fopen(path, "a");
    if (file == nullptr) return 1;
    const int write_result = std::fputs("A", file);
    const int close_result = std::fclose(file);
    return (write_result < 0 || close_result != 0) ? 1 : 0;
}
int stop() noexcept {
    const char* path = std::getenv("SYMOD_TEST_SHUTDOWN_LOG");
    if (path == nullptr) return 1;
    FILE* file = std::fopen(path, "a");
    if (file == nullptr) return 1;
    const int write_result = std::fputs("A", file);
    const int close_result = std::fclose(file);
    return (write_result < 0 || close_result != 0) ? 1 : 0;
}
constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.graph.a",
    "SyMod dependency graph fixture A",
    &start,
    &stop,
    nullptr,
    0,
};
}
extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept { return &descriptor; }
