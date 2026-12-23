#include "coverage_process_exit.hpp"
#include <symod/plugin.hpp>

#include <catch2/catch_test_macros.hpp>

#include <dlfcn.h>
#include <stdexcept>
#include <utility>
#include <sys/wait.h>
#include <unistd.h>

namespace {
class PluginProbe final {
public:
    explicit PluginProbe(const char* path)
        : handle_{dlopen(path, RTLD_NOW | RTLD_LOCAL)} {
        if (handle_ == nullptr) {
            throw std::runtime_error{dlerror()};
        }
    }

    PluginProbe(const PluginProbe&) = delete;
    PluginProbe& operator=(const PluginProbe&) = delete;

    ~PluginProbe() {
        dlclose(handle_);
    }

    [[nodiscard]] int start_calls() const {
        using Function = int (*)();
        const auto function = reinterpret_cast<Function>(dlsym(handle_, "symod_test_start_calls"));
        if (function == nullptr) {
            throw std::runtime_error{"missing symod_test_start_calls"};
        }
        return function();
    }

    void reset_start_calls() const {
        using Function = void (*)();
        const auto function = reinterpret_cast<Function>(dlsym(handle_, "symod_test_reset_start_calls"));
        if (function == nullptr) {
            throw std::runtime_error{"missing symod_test_reset_start_calls"};
        }
        function();
    }

    [[nodiscard]] int stop_calls() const {
        using Function = int (*)();
        const auto function = reinterpret_cast<Function>(dlsym(handle_, "symod_test_stop_calls"));
        if (function == nullptr) {
            throw std::runtime_error{"missing symod_test_stop_calls"};
        }
        return function();
    }

    void reset_stop_calls() const {
        using Function = void (*)();
        const auto function = reinterpret_cast<Function>(dlsym(handle_, "symod_test_reset_stop_calls"));
        if (function == nullptr) {
            throw std::runtime_error{"missing symod_test_reset_stop_calls"};
        }
        function();
    }

private:
    void* handle_{};
};

void move_assign(symod::Plugin& target, symod::Plugin& source) noexcept {
    target = std::move(source);
}
}

TEST_CASE("starting a loaded plugin transitions it to running") {
    auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
    REQUIRE(plugin.state() == symod::PluginState::loaded);

    plugin.start();

    REQUIRE(plugin.state() == symod::PluginState::running);
}

TEST_CASE("stopping a running plugin transitions it to stopped") {
    auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
    plugin.start();
    REQUIRE(plugin.state() == symod::PluginState::running);

    plugin.stop();

    REQUIRE(plugin.state() == symod::PluginState::stopped);
}

TEST_CASE("starting a plugin invokes its start callback") {
    PluginProbe probe{SYMOD_VALID_PLUGIN_PATH};
    probe.reset_start_calls();
    auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
    REQUIRE(probe.start_calls() == 0);

    plugin.start();

    REQUIRE(probe.start_calls() == 1);
}

TEST_CASE("a failed start callback is reported and leaves the plugin loaded") {
    auto plugin = symod::Plugin::load(SYMOD_FAILING_LIFECYCLE_PLUGIN_PATH);
    REQUIRE(plugin.state() == symod::PluginState::loaded);

    CHECK_THROWS_AS(plugin.start(), symod::PluginLifecycleError);
    CHECK(plugin.state() == symod::PluginState::loaded);
}

TEST_CASE("stopping a plugin invokes its stop callback") {
    PluginProbe probe{SYMOD_VALID_PLUGIN_PATH};
    probe.reset_stop_calls();
    auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
    plugin.start();
    REQUIRE(probe.stop_calls() == 0);

    plugin.stop();

    REQUIRE(probe.stop_calls() == 1);
}

TEST_CASE("a failed stop callback is reported and leaves the plugin running") {
    auto plugin = symod::Plugin::load(SYMOD_FAILING_STOP_PLUGIN_PATH);
    plugin.start();
    REQUIRE(plugin.state() == symod::PluginState::running);

    CHECK_THROWS_AS(plugin.stop(), symod::PluginLifecycleError);
    CHECK(plugin.state() == symod::PluginState::running);
}

TEST_CASE("plugin lifecycle contains exceptions escaping plugin callbacks") {
    SECTION("throwing start callback") {
        auto plugin = symod::Plugin::load(SYMOD_THROWING_START_PLUGIN_PATH);
        REQUIRE(plugin.state() == symod::PluginState::loaded);

        CHECK_THROWS_AS(plugin.start(), symod::PluginLifecycleError);
        CHECK(plugin.state() == symod::PluginState::loaded);
    }

    SECTION("throwing stop callback") {
        auto plugin = symod::Plugin::load(SYMOD_THROWING_STOP_PLUGIN_PATH);
        plugin.start();
        REQUIRE(plugin.state() == symod::PluginState::running);

        CHECK_THROWS_AS(plugin.stop(), symod::PluginLifecycleError);
        CHECK(plugin.state() == symod::PluginState::running);
    }
}


TEST_CASE("starting an already running plugin is rejected without invoking its callback again") {
    PluginProbe probe{SYMOD_VALID_PLUGIN_PATH};
    probe.reset_start_calls();
    auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);

    plugin.start();
    REQUIRE(plugin.state() == symod::PluginState::running);
    REQUIRE(probe.start_calls() == 1);

    CHECK_THROWS_AS(plugin.start(), symod::PluginLifecycleError);
    CHECK(plugin.state() == symod::PluginState::running);
    CHECK(probe.start_calls() == 1);
}


TEST_CASE("stopping a loaded plugin is rejected without invoking its callback") {
    PluginProbe probe{SYMOD_VALID_PLUGIN_PATH};
    probe.reset_stop_calls();
    auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);

    REQUIRE(plugin.state() == symod::PluginState::loaded);
    REQUIRE(probe.stop_calls() == 0);

    CHECK_THROWS_AS(plugin.stop(), symod::PluginLifecycleError);
    CHECK(plugin.state() == symod::PluginState::loaded);
    CHECK(probe.stop_calls() == 0);
}


TEST_CASE("stopping an already stopped plugin is rejected without invoking its callback again") {
    PluginProbe probe{SYMOD_VALID_PLUGIN_PATH};
    probe.reset_stop_calls();
    auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);

    plugin.start();
    plugin.stop();
    REQUIRE(plugin.state() == symod::PluginState::stopped);
    REQUIRE(probe.stop_calls() == 1);

    CHECK_THROWS_AS(plugin.stop(), symod::PluginLifecycleError);
    CHECK(plugin.state() == symod::PluginState::stopped);
    CHECK(probe.stop_calls() == 1);
}

TEST_CASE("unloading a loaded plugin transitions it to unloaded") {
    auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
    REQUIRE(plugin.state() == symod::PluginState::loaded);

    plugin.unload();

    REQUIRE(plugin.state() == symod::PluginState::unloaded);
}

TEST_CASE("unloading a running plugin is rejected without partially releasing it") {
    auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
    plugin.start();
    REQUIRE(plugin.state() == symod::PluginState::running);

    CHECK_THROWS_AS(plugin.unload(), symod::PluginLifecycleError);
    CHECK(plugin.state() == symod::PluginState::running);

    // If unload partially released the DSO, this callback path would no longer be valid.
    CHECK_NOTHROW(plugin.stop());
    CHECK(plugin.state() == symod::PluginState::stopped);
}

TEST_CASE("unloading a stopped plugin transitions it to unloaded without repeating lifecycle callbacks") {
    PluginProbe probe{SYMOD_VALID_PLUGIN_PATH};
    probe.reset_stop_calls();
    auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);

    plugin.start();
    plugin.stop();
    REQUIRE(plugin.state() == symod::PluginState::stopped);
    REQUIRE(probe.stop_calls() == 1);

    plugin.unload();

    CHECK(plugin.state() == symod::PluginState::unloaded);
    CHECK(probe.stop_calls() == 1);
}

TEST_CASE("an unloaded plugin rejects lifecycle operations without invoking plugin callbacks") {
    PluginProbe probe{SYMOD_VALID_PLUGIN_PATH};
    probe.reset_start_calls();
    probe.reset_stop_calls();
    auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);

    plugin.unload();
    REQUIRE(plugin.state() == symod::PluginState::unloaded);
    REQUIRE(probe.start_calls() == 0);
    REQUIRE(probe.stop_calls() == 0);

    CHECK_THROWS_AS(plugin.start(), symod::PluginLifecycleError);
    CHECK_THROWS_AS(plugin.stop(), symod::PluginLifecycleError);
    CHECK(plugin.state() == symod::PluginState::unloaded);
    CHECK(probe.start_calls() == 0);
    CHECK(probe.stop_calls() == 0);
}

TEST_CASE("unloading an already unloaded plugin is an idempotent no-op") {
    auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);

    plugin.unload();
    REQUIRE(plugin.state() == symod::PluginState::unloaded);

    CHECK_NOTHROW(plugin.unload());
    CHECK(plugin.state() == symod::PluginState::unloaded);
}

TEST_CASE("move construction transfers plugin ownership and leaves the source inert") {
    PluginProbe probe{SYMOD_VALID_PLUGIN_PATH};
    probe.reset_start_calls();
    probe.reset_stop_calls();

    auto source = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
    REQUIRE(source.state() == symod::PluginState::loaded);

    auto target = std::move(source);

    CHECK(source.state() == symod::PluginState::unloaded);
    CHECK_THROWS_AS(source.start(), symod::PluginLifecycleError);
    CHECK_THROWS_AS(source.stop(), symod::PluginLifecycleError);
    CHECK_NOTHROW(source.unload());
    CHECK(probe.start_calls() == 0);
    CHECK(probe.stop_calls() == 0);

    REQUIRE(target.state() == symod::PluginState::loaded);
    CHECK_NOTHROW(target.start());
    CHECK(target.state() == symod::PluginState::running);
    CHECK(probe.start_calls() == 1);
    CHECK_NOTHROW(target.stop());
    CHECK(target.state() == symod::PluginState::stopped);
    CHECK(probe.stop_calls() == 1);
}

TEST_CASE("move assignment transfers plugin ownership and leaves the source inert") {
    PluginProbe probe{SYMOD_VALID_PLUGIN_PATH};
    probe.reset_start_calls();
    probe.reset_stop_calls();

    auto source = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
    auto target = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
    REQUIRE(source.state() == symod::PluginState::loaded);
    REQUIRE(target.state() == symod::PluginState::loaded);

    target = std::move(source);

    CHECK(source.state() == symod::PluginState::unloaded);
    CHECK_THROWS_AS(source.start(), symod::PluginLifecycleError);
    CHECK_THROWS_AS(source.stop(), symod::PluginLifecycleError);
    CHECK_NOTHROW(source.unload());
    CHECK(probe.start_calls() == 0);
    CHECK(probe.stop_calls() == 0);

    REQUIRE(target.state() == symod::PluginState::loaded);
    CHECK_NOTHROW(target.start());
    CHECK(target.state() == symod::PluginState::running);
    CHECK(probe.start_calls() == 1);
    CHECK_NOTHROW(target.stop());
    CHECK(target.state() == symod::PluginState::stopped);
    CHECK(probe.stop_calls() == 1);
}

TEST_CASE("self move assignment preserves plugin ownership and lifecycle") {
    PluginProbe probe{SYMOD_VALID_PLUGIN_PATH};
    probe.reset_start_calls();
    probe.reset_stop_calls();

    auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
    REQUIRE(plugin.state() == symod::PluginState::loaded);

    move_assign(plugin, plugin);

    CHECK(plugin.state() == symod::PluginState::loaded);
    CHECK_NOTHROW(plugin.start());
    CHECK(plugin.state() == symod::PluginState::running);
    CHECK(probe.start_calls() == 1);
    CHECK_NOTHROW(plugin.stop());
    CHECK(plugin.state() == symod::PluginState::stopped);
    CHECK(probe.stop_calls() == 1);
}

namespace {
[[nodiscard]] bool is_library_loaded(const char* path) {
    void* handle = ::dlopen(path, RTLD_NOW | RTLD_LOCAL | RTLD_NOLOAD);
    if (handle == nullptr) {
        return false;
    }
    ::dlclose(handle);
    return true;
}
}

TEST_CASE("destroying a loaded plugin releases its shared library") {
    REQUIRE_FALSE(is_library_loaded(SYMOD_VALID_PLUGIN_PATH));

    {
        auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
        REQUIRE(plugin.state() == symod::PluginState::loaded);
        REQUIRE(is_library_loaded(SYMOD_VALID_PLUGIN_PATH));
    }

    CHECK_FALSE(is_library_loaded(SYMOD_VALID_PLUGIN_PATH));
}

TEST_CASE("destroying a stopped plugin releases its shared library") {
    REQUIRE_FALSE(is_library_loaded(SYMOD_VALID_PLUGIN_PATH));

    {
        auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
        plugin.start();
        plugin.stop();
        REQUIRE(plugin.state() == symod::PluginState::stopped);
        REQUIRE(is_library_loaded(SYMOD_VALID_PLUGIN_PATH));
    }

    CHECK_FALSE(is_library_loaded(SYMOD_VALID_PLUGIN_PATH));
}

TEST_CASE("destroying an explicitly unloaded plugin does not reload or retain its shared library") {
    REQUIRE_FALSE(is_library_loaded(SYMOD_VALID_PLUGIN_PATH));

    {
        auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
        REQUIRE(is_library_loaded(SYMOD_VALID_PLUGIN_PATH));
        plugin.unload();
        REQUIRE(plugin.state() == symod::PluginState::unloaded);
        REQUIRE_FALSE(is_library_loaded(SYMOD_VALID_PLUGIN_PATH));
    }

    CHECK_FALSE(is_library_loaded(SYMOD_VALID_PLUGIN_PATH));
}

TEST_CASE("destroying a moved-from plugin does not release the moved-to plugin library") {
    REQUIRE_FALSE(is_library_loaded(SYMOD_VALID_PLUGIN_PATH));

    auto target = [&] {
        auto source = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
        REQUIRE(is_library_loaded(SYMOD_VALID_PLUGIN_PATH));
        auto moved = std::move(source);
        REQUIRE(source.state() == symod::PluginState::unloaded);
        return moved;
    }();

    REQUIRE(target.state() == symod::PluginState::loaded);
    CHECK(is_library_loaded(SYMOD_VALID_PLUGIN_PATH));
    target.unload();
    CHECK_FALSE(is_library_loaded(SYMOD_VALID_PLUGIN_PATH));
}

TEST_CASE("destroying a running plugin best-effort stops it before releasing ownership") {
    PluginProbe probe{SYMOD_VALID_PLUGIN_PATH};
    probe.reset_start_calls();
    probe.reset_stop_calls();

    {
        auto plugin = symod::Plugin::load(SYMOD_VALID_PLUGIN_PATH);
        plugin.start();
        REQUIRE(plugin.state() == symod::PluginState::running);
        REQUIRE(probe.start_calls() == 1);
        REQUIRE(probe.stop_calls() == 0);
    }

    CHECK(probe.stop_calls() == 1);
}


TEST_CASE("a failing destructor stop callback does not escape and still releases ownership") {
    REQUIRE_FALSE(is_library_loaded(SYMOD_FAILING_STOP_PLUGIN_PATH));

    CHECK_NOTHROW([] {
        auto plugin = symod::Plugin::load(SYMOD_FAILING_STOP_PLUGIN_PATH);
        plugin.start();
        REQUIRE(plugin.state() == symod::PluginState::running);
        REQUIRE(is_library_loaded(SYMOD_FAILING_STOP_PLUGIN_PATH));
    }());

    CHECK_FALSE(is_library_loaded(SYMOD_FAILING_STOP_PLUGIN_PATH));
}

TEST_CASE("plugin destruction contains exceptions escaping the stop callback") {
    const pid_t child = ::fork();
    REQUIRE(child >= 0);

    if (child == 0) {
        {
            auto plugin = symod::Plugin::load(SYMOD_THROWING_STOP_PLUGIN_PATH);
            plugin.start();
            if (plugin.state() != symod::PluginState::running) {
                test_process_exit(2);
            }
        }
        test_process_exit(0);
    }

    int status{};
    REQUIRE(::waitpid(child, &status, 0) == child);
    REQUIRE(WIFEXITED(status));
    CHECK(WEXITSTATUS(status) == 0);
}
