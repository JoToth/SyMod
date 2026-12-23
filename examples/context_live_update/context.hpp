#pragma once
#include <cstddef>
#include <cstdint>

// Fixed-width little-endian state fields, independent of C++ struct padding.
inline void put_field(std::byte* p, std::uint64_t value) {
    for (unsigned i = 0; i < 8; ++i) p[i] = std::byte((value >> (8 * i)) & 255);
}
inline std::uint64_t get_field(const std::byte* p) {
    std::uint64_t value = 0;
    for (unsigned i = 0; i < 8; ++i) value |= std::uint64_t(std::to_integer<unsigned>(p[i])) << (8 * i);
    return value;
}
struct ContextResult {
    std::uint64_t count, sum, maximum;
    unsigned schema;
};
using ContextProcess = ContextResult (*)(unsigned);
