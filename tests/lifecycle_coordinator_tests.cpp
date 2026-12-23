#include <symod/lifecycle_coordinator.hpp>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <future>
#include <optional>

TEST_CASE("lifecycle coordinator serializes concurrent lifecycle transactions") {
    using namespace std::chrono_literals;

    symod::LifecycleCoordinator coordinator;
    std::optional<symod::LifecycleCoordinator::Lease> first{coordinator.acquire()};

    auto second = std::async(std::launch::async, [&coordinator] {
        auto lease = coordinator.acquire();
        return true;
    });

    const auto before_release = second.wait_for(50ms);
    first.reset();
    CHECK(second.get());

    CHECK(before_release == std::future_status::timeout);
}
