#include <symod/plugin_manager.hpp>

#include <chrono>
#include <filesystem>
#include <future>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace {
using namespace std::chrono_literals;
constexpr std::string_view plugin_id{"symod.example.best-practices"};

void wait_until_gate_closed(symod::PluginManager& manager) {
    for (int attempt = 0; attempt < 500; ++attempt) {
        if (!manager.try_acquire_call(plugin_id).has_value()) {
            return;
        }
        std::this_thread::sleep_for(1ms);
    }
    throw std::runtime_error{"call gate did not close"};
}

void require_blocked(std::future<void>& operation, std::string_view operation_name) {
    if (operation.wait_for(0ms) != std::future_status::timeout) {
        throw std::runtime_error{std::string{operation_name} + " completed before the live call handle was released"};
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: symod_production_best_practices <plugin-v1> <plugin-v2>\n";
        return 2;
    }

    try {
        const std::filesystem::path plugin_v1{argv[1]};
        const std::filesystem::path plugin_v2{argv[2]};
        symod::PluginManager manager;

        // Best practice #1: keep plugin access behind PluginCallHandle. A live handle
        // owns a call lease, so destructive lifecycle work must quiesce behind it.
        manager.load(plugin_v1);
        std::optional<symod::PluginCallHandle> call_handle{
            manager.try_acquire_plugin(plugin_id)};
        if (!call_handle || (*call_handle)->metadata().id != plugin_id) {
            throw std::runtime_error{"failed to acquire initial PluginCallHandle"};
        }
        std::cout << "call handle acquired plugin=" << plugin_id << '\n';

        auto unload = std::async(std::launch::async, [&manager] {
            manager.unload(plugin_id);
        });
        wait_until_gate_closed(manager);
        require_blocked(unload, "unload");
        std::cout << "unload blocked while call handle is live\n";

        call_handle.reset();
        unload.get();
        std::cout << "unload completed after call handle release\n";

        // Best practice #2: stateful reload follows the same quiescence rule. Keep
        // an in-flight handle while the lifecycle transaction starts, prove new call
        // admission is closed, then release the handle to allow snapshot/import/swap.
        manager.load(plugin_v1);
        manager.start(plugin_id);
        std::optional<symod::PluginCallHandle> in_flight{
            manager.try_acquire_plugin(plugin_id)};
        if (!in_flight) {
            throw std::runtime_error{"failed to acquire pre-reload PluginCallHandle"};
        }

        auto reload = std::async(std::launch::async, [&manager, &plugin_v2] {
            manager.reload_stateful(plugin_id, plugin_v2);
        });
        wait_until_gate_closed(manager);
        require_blocked(reload, "stateful reload");
        std::cout << "stateful reload blocked while call handle is live\n";

        in_flight.reset();
        reload.get();
        std::cout << "stateful reload completed after call handle release\n";

        // Best practice #3: reacquire after the transaction instead of retaining a
        // raw Plugin* across reload. The new handle points at the committed plugin.
        auto post_reload = manager.try_acquire_plugin(plugin_id);
        if (!post_reload || (*post_reload)->metadata().id != plugin_id) {
            throw std::runtime_error{"failed to reacquire plugin after stateful reload"};
        }
        std::cout << "post-reload call handle acquired plugin=" << plugin_id << '\n';
        post_reload.reset();

        // Best practice #4: explicit host shutdown closes the lifecycle cleanly.
        manager.shutdown();
        std::cout << "shutdown completed cleanly\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "production best-practices example failed: " << error.what() << '\n';
        return 1;
    }
}
