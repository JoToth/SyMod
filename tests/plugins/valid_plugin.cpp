#include <symod/attribute.hpp>
#include <symod/plugin_abi.h>
#include <symod/plugin_compatibility_abi.h>

namespace {
int start_calls = 0;
int stop_calls = 0;

int start() noexcept {
    ++start_calls;
    return 0;
}

int stop() noexcept {
    ++stop_calls;
    return 0;
}

constexpr symod::StaticAttributePack<1> attributes{
    {SYMOD_ATTRIBUTE_ABI_VERSION, sizeof(symod::StaticAttributePack<1>)},
    {{"symod.plugin.version", SYMOD_ATTRIBUTE_STRING, 0, {.string_value = "2.4.0"}}},
};


int can_transition(symod_plugin_version from, symod_plugin_version to) noexcept {
    const auto is = [](symod_plugin_version value, uint32_t major, uint32_t minor, uint32_t patch) {
        return value.major == major && value.minor == minor && value.patch == patch;
    };

    if (is(from, 2, 3, 0) && is(to, 2, 4, 0)) {
        return 1; // supported upgrade
    }
    if (is(from, 2, 4, 0) && is(to, 2, 3, 0)) {
        return 1; // supported downgrade
    }
    if (is(from, 2, 4, 0) && is(to, 2, 5, 0)) {
        return 1; // another supported upgrade edge
    }
    // Deliberately asymmetric: 2.5.0 -> 2.4.0 is not supported.
    return 0;
}

constexpr symod_plugin_compatibility_api compatibility_api{
    SYMOD_PLUGIN_COMPATIBILITY_ABI_VERSION,
    &can_transition,
};

constexpr symod_plugin_descriptor descriptor{
    SYMOD_PLUGIN_ABI_VERSION,
    "symod.test.valid",
    "SyMod valid test plugin",
    &start,
    &stop,
    nullptr,
    0,
    &attributes.header,
    {2, 4, 0},
};
}

extern "C" const symod_plugin_descriptor* symod_plugin_entry() noexcept {
    return &descriptor;
}

extern "C" int symod_test_start_calls() noexcept {
    return start_calls;
}

extern "C" void symod_test_reset_start_calls() noexcept {
    start_calls = 0;
}

extern "C" int symod_test_stop_calls() noexcept {
    return stop_calls;
}

extern "C" void symod_test_reset_stop_calls() noexcept {
    stop_calls = 0;
}

extern "C" const symod_plugin_compatibility_api* symod_plugin_compatibility_entry() noexcept {
    return &compatibility_api;
}
