#include <symod/plugin_abi.h>

#include <cstdlib>
#include <fstream>

namespace {

__attribute__((constructor)) void on_dso_load() {
    if (const char* marker = std::getenv("SYMOD_TEST_PRE_ADMISSION_MARKER"); marker != nullptr) {
        std::ofstream out{marker, std::ios::app};
        out << 'L';
    }
}

int start() noexcept { return 0; }
int stop() noexcept { return 0; }

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.pre-admission-execution",
    "SyMod pre-admission execution probe",
    &start,
    &stop,
    nullptr,
    0,
    nullptr,
    {1, 0, 0},
};

} // namespace

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept {
    return &descriptor;
}
