#pragma once

#include <cstddef>
#include <symod/attribute_abi.h>

namespace symod {

[[nodiscard]] bool validate_attribute_pack(const symod_attribute_pack& pack) noexcept;
[[nodiscard]] std::size_t attribute_count(const symod_attribute_pack& pack) noexcept;

template <std::size_t N>
struct StaticAttributePack {
    symod_attribute_pack header;
    symod_attribute attributes[N];
};

} // namespace symod
