#include <symod/plugin_manager.hpp>
#include <cstdlib>
#include <new>

namespace {
thread_local int remaining = -1;
thread_local bool injected = false;
}
extern "C" void* __real__Znwm(std::size_t);
extern "C" void* __wrap__Znwm(std::size_t size) {
    if (remaining == 0) {
        remaining = -1;
        injected = true;
        throw std::bad_alloc{};
    }
    if (remaining > 0) --remaining;
    return __real__Znwm(size);
}
int main() {
    // Fail each allocation in turn. A failed load must leave no registered plugin.
    for (int index = 0; index < 512; ++index) {
        symod::PluginManager manager;
        injected = false;
        remaining = index;
        bool failed = false;
        try { manager.load(SYMOD_VALID_PLUGIN_PATH); }
        catch (const std::bad_alloc&) { failed = true; }
        remaining = -1;
        if (failed) {
            if (!injected || manager.try_acquire_plugin("symod.test.valid")) return 1;
            manager.load(SYMOD_VALID_PLUGIN_PATH);
        }
        if (!manager.try_acquire_plugin("symod.test.valid")) return 2;
        manager.shutdown();
        if (!injected) return failed ? 3 : 0;
    }
    return 4;
}
