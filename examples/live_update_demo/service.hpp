#pragma once
#include <cstdint>

// Example-specific service ABI, used only while a PluginCallHandle is held.
struct DemoResult {
    std::uint64_t processed;
    int output;
};
using DemoProcess = DemoResult (*)(int);
