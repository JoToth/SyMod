#include <symod/plugin_abi.h>
namespace {
int start() { return 0; }
int stop() { return 0; }
#if DEMO_ROLE == 1
constexpr auto id = "demo.storage";
constexpr auto name = "Storage";
#elif DEMO_ROLE == 2
constexpr auto id = "demo.service";
constexpr auto name = "Service";
#else
constexpr auto id = "demo.worker";
constexpr auto name = "Worker";
#endif
constexpr symod_plugin_dependency dependencies[] = {{"demo.storage", nullptr, {}}};
constexpr symod_plugin_descriptor descriptor{SYMOD_PLUGIN_ABI_VERSION, id, name,
    &start, &stop, DEMO_ROLE == 2 ? dependencies : nullptr, DEMO_ROLE == 2 ? 1u : 0u,
    nullptr, {1, 0, 0}};
}
extern "C" const symod_plugin_descriptor* symod_plugin_entry() { return &descriptor; }
