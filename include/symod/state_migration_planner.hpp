#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace symod {

struct StateSchemaVersion final {
    std::uint32_t value;

    [[nodiscard]] auto operator<=>(const StateSchemaVersion&) const = default;
};

struct StateEnvelope final {
    StateSchemaVersion schema;
    std::vector<std::byte> payload;
};

using StateMigrationConverter = bool (*)(
    std::span<const std::byte> source,
    std::vector<std::byte>& destination);

struct StateMigrationTransition final {
    StateSchemaVersion from;
    StateSchemaVersion to;
    StateMigrationConverter converter;

    [[nodiscard]] bool operator==(const StateMigrationTransition&) const = default;
};

struct StateMigrationPlan final {
    std::vector<StateMigrationTransition> transitions;
};

class StateMigrationPlanner final {
public:
    [[nodiscard]] std::optional<StateMigrationPlan> plan(
        const StateEnvelope& state,
        StateSchemaVersion target_schema,
        std::span<const StateMigrationTransition> available_transitions) const;
};

} // namespace symod
