#include <symod/plugin_abi.h>

#include <cstdio>
#include <cstdlib>

namespace {

int start_plugin() {
    return 0;
}

int stop_plugin() {
    const char* path = std::getenv("SYMOD_TEST_SHUTDOWN_LOG");
    if (path == nullptr) {
        return 1;
    }

    FILE* file = std::fopen(path, "a");
    if (file == nullptr) {
        return 1;
    }

    const int write_result = std::fputs("B", file);
    const int close_result = std::fclose(file);
    if (write_result < 0 || close_result != 0) {
        return 1;
    }

    return 1; // Deliberate lifecycle failure after making the attempt observable.
}

const symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.shutdown.failing-b",
    "SyMod shutdown failure-continuation fixture B",
    &start_plugin,
    &stop_plugin,
};

} // namespace

extern "C" const symod_plugin_descriptor* symod_plugin_entry() {
    return &descriptor;
}
