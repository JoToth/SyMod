#pragma once
#include <cstdint>

// Example-specific ABI. Calls must be made while holding a SyMod call handle.
struct CounterStep {
    std::int64_t value;
    int increment;
};
using CounterTick = CounterStep (*)();
