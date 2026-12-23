#include <symod/plugin_abi.h>
#include <unistd.h>

namespace {
int event_fd = -1;
void notify(char event) {
    if (event_fd >= 0) {
        const auto ignored = ::write(event_fd, &event, 1);
        (void)ignored;
    }
}
int start() { return 0; }
int stop() { notify('S'); return 0; }
__attribute__((destructor)) void on_unload() { notify('U'); }
constexpr symod_plugin_descriptor descriptor{SYMOD_PLUGIN_ABI_VERSION, "demo.unload",
    "Unload probe", start, stop, nullptr, 0, nullptr, {1,0,0}};
}
extern "C" const symod_plugin_descriptor* symod_plugin_entry() { return &descriptor; }
extern "C" void symod_probe_set_fd(int fd) { event_fd = fd; }
