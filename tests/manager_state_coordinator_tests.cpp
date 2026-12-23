#include <symod/manager_state_coordinator.hpp>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <future>
#include <optional>

TEST_CASE("manager state coordinator allows shared reads and serializes writers") {
    using namespace std::chrono_literals;

    symod::ManagerStateCoordinator coordinator;

    std::optional<symod::ManagerStateCoordinator::ReadLease> first_reader{
        coordinator.acquire_read()};
    std::optional<symod::ManagerStateCoordinator::ReadLease> second_reader{
        coordinator.acquire_read()};

    std::promise<void> writer_acquired_promise;
    auto writer_acquired = writer_acquired_promise.get_future();
    std::promise<void> release_writer_promise;
    auto release_writer = release_writer_promise.get_future().share();

    auto writer = std::async(std::launch::async, [&] {
        auto writer_lease = coordinator.acquire_write();
        writer_acquired_promise.set_value();
        release_writer.wait();
        (void)writer_lease;
    });

    REQUIRE(writer_acquired.wait_for(50ms) == std::future_status::timeout);

    first_reader.reset();
    second_reader.reset();

    REQUIRE(writer_acquired.wait_for(200ms) == std::future_status::ready);

    std::promise<void> reader_acquired_promise;
    auto reader_acquired = reader_acquired_promise.get_future();
    auto reader = std::async(std::launch::async, [&] {
        auto reader_lease = coordinator.acquire_read();
        reader_acquired_promise.set_value();
        (void)reader_lease;
    });

    CHECK(reader_acquired.wait_for(50ms) == std::future_status::timeout);

    release_writer_promise.set_value();
    writer.get();

    REQUIRE(reader_acquired.wait_for(200ms) == std::future_status::ready);
    reader.get();
}
