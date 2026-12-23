#include <symod/active_call_gate.hpp>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <future>

using namespace std::chrono_literals;

TEST_CASE("active call gate closes to new work and waits for in-flight leases") {
    symod::ActiveCallGate gate;

    CHECK(gate.accepting_calls());

    auto first = gate.try_acquire();
    auto second = gate.try_acquire();
    REQUIRE(first.has_value());
    REQUIRE(second.has_value());
    CHECK(gate.active_calls() == 2);

    auto quiesce = std::async(std::launch::async, [&gate] {
        gate.close_and_wait();
    });

    REQUIRE(quiesce.wait_for(20ms) == std::future_status::timeout);
    CHECK_FALSE(gate.accepting_calls());
    CHECK_FALSE(gate.try_acquire().has_value());

    first.reset();
    CHECK(gate.active_calls() == 1);
    REQUIRE(quiesce.wait_for(20ms) == std::future_status::timeout);

    second.reset();
    REQUIRE(quiesce.wait_for(500ms) == std::future_status::ready);
    quiesce.get();

    CHECK(gate.active_calls() == 0);
    CHECK_FALSE(gate.accepting_calls());
    CHECK_FALSE(gate.try_acquire().has_value());
}
