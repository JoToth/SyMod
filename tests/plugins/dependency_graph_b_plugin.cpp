#include <symod/plugin_abi.h>
#include <cstdio>
#include <cstdlib>
namespace {
int start() noexcept {
    const char* path = std::getenv("SYMOD_TEST_STARTUP_LOG");
    if (path == nullptr) return 0;
    FILE* file = std::fopen(path, "a");
    if (file == nullptr) return 1;
    const int write_result = std::fputs("B", file);
    const int close_result = std::fclose(file);
    return (write_result < 0 || close_result != 0) ? 1 : 0;
}
int stop() noexcept {
    const char* path = std::getenv("SYMOD_TEST_SHUTDOWN_LOG"); if (path == nullptr) return 1;
    FILE* file = std::fopen(path, "a"); if (file == nullptr) return 1;
    const int wr = std::fputs("B", file); const int cl = std::fclose(file); return (wr < 0 || cl != 0) ? 1 : 0;
}
constexpr symod_plugin_dependency dependencies[]{{"symod.test.graph.a", nullptr}};
constexpr symod_plugin_descriptor descriptor{SYMOD_PLUGIN_ABI_VERSION,"symod.test.graph.b","SyMod dependency graph fixture B",&start,&stop,dependencies,1};
}
extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept { return &descriptor; }
