#pragma once

#include <compare>
#include <cstdint>

namespace symod {

struct PluginVersion final {
    std::uint32_t major{};
    std::uint32_t minor{};
    std::uint32_t patch{};

    [[nodiscard]] auto operator<=>(const PluginVersion&) const = default;
};

} // namespace symod
