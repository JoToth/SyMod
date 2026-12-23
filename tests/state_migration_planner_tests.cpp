#include <catch2/catch_test_macros.hpp>
#include <symod/state_migration_planner.hpp>
#include <symod/state_migration_executor.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace {

bool migrate_schema_1_to_2(std::span<const std::byte>, std::vector<std::byte>&) {
    return true;
}

bool migrate_schema_2_to_3(std::span<const std::byte>, std::vector<std::byte>&) {
    return true;
}

} // namespace

TEST_CASE("state migration planner finds a converter-backed schema route for a host-owned state envelope") {
    using symod::StateEnvelope;
    using symod::StateMigrationTransition;
    using symod::StateSchemaVersion;

    constexpr StateSchemaVersion schema_1{1};
    constexpr StateSchemaVersion schema_2{2};
    constexpr StateSchemaVersion schema_3{3};

    const StateEnvelope state{
        .schema = schema_1,
        .payload = {std::byte{0x10}, std::byte{0x20}},
    };

    const std::array available_transitions{
        StateMigrationTransition{schema_1, schema_2, migrate_schema_1_to_2},
        StateMigrationTransition{schema_2, schema_3, migrate_schema_2_to_3},
    };

    const symod::StateMigrationPlanner planner;
    const auto plan = planner.plan(state, schema_3, available_transitions);

    REQUIRE(plan.has_value());
    REQUIRE(plan->transitions == std::vector<StateMigrationTransition>{
        StateMigrationTransition{schema_1, schema_2, migrate_schema_1_to_2},
        StateMigrationTransition{schema_2, schema_3, migrate_schema_2_to_3},
    });
}

TEST_CASE("state migration planner returns no plan when target schema is unreachable") {
    using symod::StateEnvelope;
    using symod::StateMigrationTransition;
    using symod::StateSchemaVersion;

    constexpr StateSchemaVersion schema_1{1};
    constexpr StateSchemaVersion schema_2{2};
    constexpr StateSchemaVersion schema_3{3};

    const StateEnvelope state{
        .schema = schema_1,
        .payload = {std::byte{0x10}},
    };

    const std::array available_transitions{
        StateMigrationTransition{schema_1, schema_2, migrate_schema_1_to_2},
    };

    const symod::StateMigrationPlanner planner;
    REQUIRE_FALSE(planner.plan(state, schema_3, available_transitions).has_value());
}

TEST_CASE("state migration executor applies a planned converter chain atomically to host-owned state") {
    using symod::StateEnvelope;
    using symod::StateMigrationExecutor;
    using symod::StateMigrationPlan;
    using symod::StateMigrationTransition;
    using symod::StateSchemaVersion;

    constexpr StateSchemaVersion schema_1{1};
    constexpr StateSchemaVersion schema_2{2};
    constexpr StateSchemaVersion schema_3{3};

    const auto convert_1_to_2 = +[](std::span<const std::byte> source, std::vector<std::byte>& destination) {
        destination.assign(source.begin(), source.end());
        destination.push_back(std::byte{0x22});
        return true;
    };

    const auto convert_2_to_3 = +[](std::span<const std::byte> source, std::vector<std::byte>& destination) {
        destination.assign(source.begin(), source.end());
        destination.push_back(std::byte{0x33});
        return true;
    };

    const auto fail_2_to_3 = +[](std::span<const std::byte>, std::vector<std::byte>&) {
        return false;
    };

    const StateEnvelope original{
        .schema = schema_1,
        .payload = {std::byte{0x11}},
    };

    const StateMigrationExecutor executor;
    const StateMigrationPlan successful_plan{{
        StateMigrationTransition{schema_1, schema_2, convert_1_to_2},
        StateMigrationTransition{schema_2, schema_3, convert_2_to_3},
    }};

    const auto migrated = executor.execute(original, successful_plan);

    REQUIRE(migrated.has_value());
    REQUIRE(migrated->schema == schema_3);
    REQUIRE(migrated->payload == std::vector<std::byte>{std::byte{0x11}, std::byte{0x22}, std::byte{0x33}});
    REQUIRE(original.schema == schema_1);
    REQUIRE(original.payload == std::vector<std::byte>{std::byte{0x11}});

    const StateMigrationPlan failing_plan{{
        StateMigrationTransition{schema_1, schema_2, convert_1_to_2},
        StateMigrationTransition{schema_2, schema_3, fail_2_to_3},
    }};

    REQUIRE_FALSE(executor.execute(original, failing_plan).has_value());
    REQUIRE(original.schema == schema_1);
    REQUIRE(original.payload == std::vector<std::byte>{std::byte{0x11}});
}

TEST_CASE("state migration planner accepts an already-current schema as an empty plan") {
    using symod::StateEnvelope;
    using symod::StateMigrationTransition;
    using symod::StateSchemaVersion;

    constexpr StateSchemaVersion schema{3};
    const StateEnvelope state{
        .schema = schema,
        .payload = {std::byte{0x42}},
    };
    const std::array<StateMigrationTransition, 0> no_transitions{};

    const symod::StateMigrationPlanner planner;
    const auto plan = planner.plan(state, schema, no_transitions);

    REQUIRE(plan.has_value());
    REQUIRE(plan->transitions.empty());
}
