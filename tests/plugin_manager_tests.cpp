#include <array>
#include <symod/plugin_manager.hpp>
#include "plugin_manager_test_access.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string_view>

#include <chrono>
#include <future>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <type_traits>
#include <utility>

static_assert(!std::is_copy_constructible_v<symod::PluginManager>);
static_assert(!std::is_copy_assignable_v<symod::PluginManager>);
static_assert(std::is_move_constructible_v<symod::PluginManager>);
static_assert(std::is_move_assignable_v<symod::PluginManager>);

TEST_CASE("plugin manager loads a plugin and finds it by id") {
    symod::PluginManager manager;

    manager.load(SYMOD_VALID_PLUGIN_PATH);

    auto* plugin = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid");
    REQUIRE(plugin != nullptr);
    CHECK(plugin->metadata().id == "symod.test.valid");
    CHECK(plugin->state() == symod::PluginState::loaded);
}

TEST_CASE("plugin manager lookup reports an unknown plugin as absent") {
    symod::PluginManager manager;

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "missing.plugin") == nullptr);
}

TEST_CASE("const plugin manager lookup finds loaded plugins and reports unknown ids") {
    symod::PluginManager manager;
    manager.load(SYMOD_VALID_PLUGIN_PATH);

    const symod::PluginManager& const_manager = manager;

    const auto* plugin = symod::detail::PluginManagerStateTestAccess::find(const_manager, "symod.test.valid");
    REQUIRE(plugin != nullptr);
    CHECK(plugin->metadata().id == "symod.test.valid");
    CHECK(plugin->state() == symod::PluginState::loaded);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(const_manager, "missing.plugin") == nullptr);
}

TEST_CASE("plugin manager rejects a duplicate plugin id without replacing the original") {
    symod::PluginManager manager;
    manager.load(SYMOD_VALID_PLUGIN_PATH);

    auto* original = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid");
    REQUIRE(original != nullptr);

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_VALID_PLUGIN_PATH),
        symod::PluginManagerError);

    auto* retained = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid");
    REQUIRE(retained == original);
    CHECK(retained->state() == symod::PluginState::loaded);
}

TEST_CASE("plugin manager unloads and removes a loaded plugin by id") {
    symod::PluginManager manager;
    manager.load(SYMOD_VALID_PLUGIN_PATH);

    REQUIRE(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") != nullptr);

    manager.unload("symod.test.valid");

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == nullptr);
}

TEST_CASE("plugin manager unloading an unknown id is an idempotent no-op") {
    symod::PluginManager manager;

    CHECK_NOTHROW(manager.unload("missing.plugin"));
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "missing.plugin") == nullptr);
}

TEST_CASE("plugin manager retains a running plugin when unload is rejected") {
    symod::PluginManager manager;
    manager.load(SYMOD_VALID_PLUGIN_PATH);

    auto* plugin = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid");
    REQUIRE(plugin != nullptr);

    plugin->start();
    REQUIRE(plugin->state() == symod::PluginState::running);

    CHECK_THROWS_AS(
        manager.unload("symod.test.valid"),
        symod::PluginLifecycleError);

    auto* retained = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid");
    REQUIRE(retained == plugin);
    CHECK(retained->state() == symod::PluginState::running);

    CHECK_NOTHROW(retained->stop());
    CHECK(retained->state() == symod::PluginState::stopped);
}


TEST_CASE("plugin manager shutdown stops and unloads plugins in reverse load order") {
    symod::PluginManager manager;

    const auto log_path = std::filesystem::temp_directory_path() / "symod-plugin-manager-shutdown-order.log";
    std::filesystem::remove(log_path);
    REQUIRE(::setenv("SYMOD_TEST_SHUTDOWN_LOG", log_path.c_str(), 1) == 0);

    manager.load(SYMOD_SHUTDOWN_A_PLUGIN_PATH);
    manager.load(SYMOD_SHUTDOWN_B_PLUGIN_PATH);

    auto* first = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.a");
    auto* second = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.b");
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);

    first->start();
    second->start();
    REQUIRE(first->state() == symod::PluginState::running);
    REQUIRE(second->state() == symod::PluginState::running);

    manager.shutdown();

    std::ifstream log{log_path};
    const std::string shutdown_order{
        std::istreambuf_iterator<char>{log},
        std::istreambuf_iterator<char>{}};

    CHECK(shutdown_order == "BA");
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.a") == nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == nullptr);

    CHECK(::unsetenv("SYMOD_TEST_SHUTDOWN_LOG") == 0);
    std::filesystem::remove(log_path);
}

TEST_CASE("plugin manager shutdown continues after a stop failure and retains only the failed plugin") {
    symod::PluginManager manager;

    const auto log_path = std::filesystem::temp_directory_path() / "symod-plugin-manager-shutdown-failure.log";
    std::filesystem::remove(log_path);
    REQUIRE(::setenv("SYMOD_TEST_SHUTDOWN_LOG", log_path.c_str(), 1) == 0);

    manager.load(SYMOD_SHUTDOWN_A_PLUGIN_PATH);
    manager.load(SYMOD_SHUTDOWN_FAILING_B_PLUGIN_PATH);
    manager.load(SYMOD_SHUTDOWN_C_PLUGIN_PATH);

    auto* first = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.a");
    auto* failing = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.failing-b");
    auto* last = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.c");
    REQUIRE(first != nullptr);
    REQUIRE(failing != nullptr);
    REQUIRE(last != nullptr);

    first->start();
    failing->start();
    last->start();

    bool reported_manager_error = false;
    try {
        manager.shutdown();
    } catch (const symod::PluginManagerError&) {
        reported_manager_error = true;
    } catch (...) {
        // A lower-level lifecycle error is not the manager-level failure policy.
    }

    CHECK(reported_manager_error);

    std::ifstream log{log_path};
    const std::string shutdown_order{
        std::istreambuf_iterator<char>{log},
        std::istreambuf_iterator<char>{}};

    CHECK(shutdown_order == "CBA");
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.a") == nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.c") == nullptr);

    auto* retained = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.failing-b");
    REQUIRE(retained != nullptr);
    CHECK(retained->metadata().id == "symod.test.shutdown.failing-b");
    CHECK(retained->state() == symod::PluginState::running);

    CHECK(::unsetenv("SYMOD_TEST_SHUTDOWN_LOG") == 0);
    std::filesystem::remove(log_path);
}

TEST_CASE("plugin manager keeps plugin addresses stable when other plugins are removed") {
    symod::PluginManager manager;

    manager.load(SYMOD_SHUTDOWN_A_PLUGIN_PATH);
    manager.load(SYMOD_SHUTDOWN_B_PLUGIN_PATH);

    auto* retained = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.b");
    REQUIRE(retained != nullptr);
    REQUIRE(retained->metadata().id == "symod.test.shutdown.b");

    manager.unload("symod.test.shutdown.a");

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.a") == nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.b") == retained);
    CHECK(retained->metadata().id == "symod.test.shutdown.b");
    CHECK(retained->state() == symod::PluginState::loaded);
}

TEST_CASE("plugin manager move construction transfers ownership and leaves the source reusable") {
    symod::PluginManager source;
    source.load(SYMOD_SHUTDOWN_A_PLUGIN_PATH);

    auto* plugin = symod::detail::PluginManagerStateTestAccess::find(source, "symod.test.shutdown.a");
    REQUIRE(plugin != nullptr);

    symod::PluginManager target{std::move(source)};

    CHECK(symod::detail::PluginManagerStateTestAccess::find(target, "symod.test.shutdown.a") == plugin);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(source, "symod.test.shutdown.a") == nullptr);

    CHECK_NOTHROW(source.load(SYMOD_SHUTDOWN_B_PLUGIN_PATH));
    CHECK(symod::detail::PluginManagerStateTestAccess::find(source, "symod.test.shutdown.b") != nullptr);
}

TEST_CASE("plugin manager move assignment transfers ownership and leaves the source reusable") {
    symod::PluginManager source;
    source.load(SYMOD_SHUTDOWN_A_PLUGIN_PATH);
    auto* transferred = symod::detail::PluginManagerStateTestAccess::find(source, "symod.test.shutdown.a");
    REQUIRE(transferred != nullptr);

    symod::PluginManager target;
    target.load(SYMOD_SHUTDOWN_B_PLUGIN_PATH);

    target = std::move(source);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(target, "symod.test.shutdown.a") == transferred);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(target, "symod.test.shutdown.b") == nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(source, "symod.test.shutdown.a") == nullptr);

    CHECK_NOTHROW(source.load(SYMOD_SHUTDOWN_C_PLUGIN_PATH));
    CHECK(symod::detail::PluginManagerStateTestAccess::find(source, "symod.test.shutdown.c") != nullptr);
}

namespace {
void self_move_assign(symod::PluginManager& target, symod::PluginManager& source) {
    target = std::move(source);
}
} // namespace

TEST_CASE("plugin manager self move assignment preserves ownership") {
    symod::PluginManager manager;
    manager.load(SYMOD_SHUTDOWN_A_PLUGIN_PATH);

    auto* plugin = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.a");
    REQUIRE(plugin != nullptr);

    self_move_assign(manager, manager);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.a") == plugin);
    CHECK(plugin->metadata().id == "symod.test.shutdown.a");
    CHECK(plugin->state() == symod::PluginState::loaded);
}

TEST_CASE("plugin manager shutdown is an idempotent no-op when already empty") {
    symod::PluginManager manager;

    CHECK_NOTHROW(manager.shutdown());
    CHECK_NOTHROW(manager.shutdown());
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "missing.plugin") == nullptr);
}

TEST_CASE("plugin manager can be reused after a successful shutdown") {
    symod::PluginManager manager;

    manager.load(SYMOD_VALID_PLUGIN_PATH);
    auto* first = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid");
    REQUIRE(first != nullptr);
    first->start();

    CHECK_NOTHROW(manager.shutdown());
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == nullptr);

    manager.load(SYMOD_VALID_PLUGIN_PATH);
    auto* second = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid");
    REQUIRE(second != nullptr);
    CHECK(second->state() == symod::PluginState::loaded);

    second->start();
    CHECK(second->state() == symod::PluginState::running);

    CHECK_NOTHROW(manager.shutdown());
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == nullptr);
}


static_assert(std::is_nothrow_destructible_v<symod::PluginManager>);

TEST_CASE("plugin manager destruction stops running plugins in reverse load order") {
    const auto log_path = std::filesystem::temp_directory_path() / "symod_manager_destructor_order.log";
    std::filesystem::remove(log_path);
    REQUIRE(::setenv("SYMOD_TEST_SHUTDOWN_LOG", log_path.c_str(), 1) == 0);

    {
        symod::PluginManager manager;
        manager.load(SYMOD_SHUTDOWN_A_PLUGIN_PATH);
        manager.load(SYMOD_SHUTDOWN_B_PLUGIN_PATH);

        auto* first = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.a");
        auto* second = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.b");
        REQUIRE(first != nullptr);
        REQUIRE(second != nullptr);
        first->start();
        second->start();
    }

    std::ifstream log{log_path};
    const std::string shutdown_order{
        std::istreambuf_iterator<char>{log},
        std::istreambuf_iterator<char>{}};
    CHECK(shutdown_order == "BA");

    CHECK(::unsetenv("SYMOD_TEST_SHUTDOWN_LOG") == 0);
    std::filesystem::remove(log_path);
}

TEST_CASE("plugin manager destruction continues after a stop failure without throwing") {
    const auto log_path = std::filesystem::temp_directory_path() / "symod_manager_destructor_failure.log";
    std::filesystem::remove(log_path);
    REQUIRE(::setenv("SYMOD_TEST_SHUTDOWN_LOG", log_path.c_str(), 1) == 0);

    {
        symod::PluginManager manager;
        manager.load(SYMOD_SHUTDOWN_A_PLUGIN_PATH);
        manager.load(SYMOD_SHUTDOWN_FAILING_B_PLUGIN_PATH);
        manager.load(SYMOD_SHUTDOWN_C_PLUGIN_PATH);

        auto* first = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.a");
        auto* failing = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.failing-b");
        auto* last = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.shutdown.c");
        REQUIRE(first != nullptr);
        REQUIRE(failing != nullptr);
        REQUIRE(last != nullptr);
        first->start();
        failing->start();
        last->start();
    }

    std::ifstream log{log_path};
    const std::string shutdown_order{
        std::istreambuf_iterator<char>{log},
        std::istreambuf_iterator<char>{}};
    CHECK(shutdown_order == "CBA");

    CHECK(::unsetenv("SYMOD_TEST_SHUTDOWN_LOG") == 0);
    std::filesystem::remove(log_path);
}

TEST_CASE("plugin manager rejects a plugin whose dependency is not loaded") {
    symod::PluginManager manager;

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_DEPENDENT_PLUGIN_PATH),
        symod::PluginManagerError);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.dependent") == nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == nullptr);
}


TEST_CASE("plugin manager start rejects an internally inconsistent missing dependency") {
    symod::PluginManager manager;

    manager.load(SYMOD_VALID_PLUGIN_PATH);
    manager.load(SYMOD_DEPENDENT_PLUGIN_PATH);

    {
        const auto state_lease = symod::detail::PluginManagerStateTestAccess::acquire_write(manager);
        symod::detail::PluginManagerStateTestAccess::erase_plugin_unchecked(manager, "symod.test.valid");
    }

    try {
        manager.start("symod.test.dependent");
        FAIL("expected missing dependency to reject plugin start");
    } catch (const symod::PluginManagerError& error) {
        CHECK(std::string_view{error.what()} == "a plugin dependency is not loaded");
    }

    auto* dependent = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.dependent");
    REQUIRE(dependent != nullptr);
    CHECK(dependent->state() == symod::PluginState::loaded);
}

TEST_CASE("plugin manager accepts a dependent plugin after its dependency is loaded") {
    symod::PluginManager manager;

    manager.load(SYMOD_VALID_PLUGIN_PATH);
    REQUIRE(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") != nullptr);

    CHECK_NOTHROW(manager.load(SYMOD_DEPENDENT_PLUGIN_PATH));

    auto* dependent = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.dependent");
    REQUIRE(dependent != nullptr);
    CHECK(dependent->metadata().dependencies.size() == 1);
    CHECK(dependent->metadata().dependencies[0].id == "symod.test.valid");
}

TEST_CASE("plugin manager rejects unloading a dependency while a dependent plugin is loaded") {
    symod::PluginManager manager;

    manager.load(SYMOD_VALID_PLUGIN_PATH);
    manager.load(SYMOD_DEPENDENT_PLUGIN_PATH);

    auto* dependency = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid");
    REQUIRE(dependency != nullptr);
    REQUIRE(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.dependent") != nullptr);

    REQUIRE_THROWS_AS(
        manager.unload("symod.test.valid"),
        symod::PluginManagerError);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == dependency);
    CHECK(dependency->state() == symod::PluginState::loaded);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.dependent") != nullptr);

    CHECK_NOTHROW(manager.unload("symod.test.dependent"));
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.dependent") == nullptr);

    CHECK_NOTHROW(manager.unload("symod.test.valid"));
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == nullptr);
}

TEST_CASE("plugin manager shutdown respects dependency order across a branched graph") {
    symod::PluginManager manager;

    const auto log_path = std::filesystem::temp_directory_path() / "symod-dependency-graph-shutdown.log";
    std::filesystem::remove(log_path);
    REQUIRE(::setenv("SYMOD_TEST_SHUTDOWN_LOG", log_path.c_str(), 1) == 0);

    manager.load(SYMOD_DEPENDENCY_GRAPH_A_PLUGIN_PATH);
    manager.load(SYMOD_DEPENDENCY_GRAPH_B_PLUGIN_PATH);
    manager.load(SYMOD_DEPENDENCY_GRAPH_C_PLUGIN_PATH);
    manager.load(SYMOD_DEPENDENCY_GRAPH_D_PLUGIN_PATH);

    for (const auto id : {"symod.test.graph.a", "symod.test.graph.b", "symod.test.graph.c", "symod.test.graph.d"}) {
        auto* plugin = symod::detail::PluginManagerStateTestAccess::find(manager, id);
        REQUIRE(plugin != nullptr);
        plugin->start();
    }

    CHECK_NOTHROW(manager.shutdown());

    std::ifstream log{log_path};
    const std::string order{
        std::istreambuf_iterator<char>{log},
        std::istreambuf_iterator<char>{}};

    const auto a = order.find('A');
    const auto b = order.find('B');
    const auto c = order.find('C');
    const auto d = order.find('D');
    REQUIRE(a != std::string::npos);
    REQUIRE(b != std::string::npos);
    REQUIRE(c != std::string::npos);
    REQUIRE(d != std::string::npos);

    CHECK(d < b);
    CHECK(d < c);
    CHECK(b < a);
    CHECK(c < a);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.graph.a") == nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.graph.b") == nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.graph.c") == nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.graph.d") == nullptr);

    CHECK(::unsetenv("SYMOD_TEST_SHUTDOWN_LOG") == 0);
    std::filesystem::remove(log_path);
}

TEST_CASE("plugin manager rejects a plugin that depends on itself") {
    symod::PluginManager manager;

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_SELF_DEPENDENT_PLUGIN_PATH),
        symod::PluginManagerError);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.self-dependent") == nullptr);
}

TEST_CASE("plugin manager load invariant prevents a two-plugin dependency cycle") {
    symod::PluginManager manager;

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_CYCLE_A_PLUGIN_PATH),
        symod::PluginManagerError);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.cycle.a") == nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.cycle.b") == nullptr);

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_CYCLE_B_PLUGIN_PATH),
        symod::PluginManagerError);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.cycle.a") == nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.cycle.b") == nullptr);
}


TEST_CASE("plugin manager starts a dependency graph in topological order") {
    symod::PluginManager manager;

    const auto log_path = std::filesystem::temp_directory_path() / "symod-dependency-graph-startup.log";
    std::filesystem::remove(log_path);
    REQUIRE(::setenv("SYMOD_TEST_STARTUP_LOG", log_path.c_str(), 1) == 0);

    manager.load(SYMOD_DEPENDENCY_GRAPH_A_PLUGIN_PATH);
    manager.load(SYMOD_DEPENDENCY_GRAPH_B_PLUGIN_PATH);
    manager.load(SYMOD_DEPENDENCY_GRAPH_C_PLUGIN_PATH);
    manager.load(SYMOD_DEPENDENCY_GRAPH_D_PLUGIN_PATH);

    CHECK_NOTHROW(manager.start("symod.test.graph.d"));

    for (const auto id : {"symod.test.graph.a", "symod.test.graph.b", "symod.test.graph.c", "symod.test.graph.d"}) {
        const auto* plugin = symod::detail::PluginManagerStateTestAccess::find(manager, id);
        REQUIRE(plugin != nullptr);
        CHECK(plugin->state() == symod::PluginState::running);
    }

    std::ifstream log{log_path};
    const std::string order{
        std::istreambuf_iterator<char>{log},
        std::istreambuf_iterator<char>{}};

    const auto a = order.find('A');
    const auto b = order.find('B');
    const auto c = order.find('C');
    const auto d = order.find('D');

    CHECK(::unsetenv("SYMOD_TEST_STARTUP_LOG") == 0);
    std::filesystem::remove(log_path);

    REQUIRE(a != std::string::npos);
    REQUIRE(b != std::string::npos);
    REQUIRE(c != std::string::npos);
    REQUIRE(d != std::string::npos);

    CHECK(a < b);
    CHECK(a < c);
    CHECK(b < d);
    CHECK(c < d);
}

TEST_CASE("plugin manager start is a no-op for an unknown plugin id") {
    symod::PluginManager manager;

    CHECK_NOTHROW(manager.start("symod.test.missing"));
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.missing") == nullptr);
}


TEST_CASE("plugin manager rejects a dependency whose minimum plugin version is not satisfied") {
    symod::PluginManager manager;

    manager.load(SYMOD_VALID_PLUGIN_PATH);
    auto* provider = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid");
    REQUIRE(provider != nullptr);
    REQUIRE(provider->metadata().attributes != nullptr);

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_PLUGIN_VERSION_MIN_UNSATISFIED_PLUGIN_PATH),
        symod::PluginManagerError);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == provider);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.plugin-version-min-unsatisfied") == nullptr);
}

TEST_CASE("plugin manager rejects a minimum release requirement against a zero release version") {
    symod::PluginManager manager;

    manager.load(SYMOD_UNVERSIONED_PROVIDER_PLUGIN_PATH);
    auto* provider = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.unversioned-provider");
    REQUIRE(provider != nullptr);
    CHECK(provider->metadata().attributes == nullptr);

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_PLUGIN_VERSION_MIN_MISSING_PROVIDER_VERSION_PLUGIN_PATH),
        symod::PluginManagerError);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.unversioned-provider") == provider);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.plugin-version-min-missing-provider-version") == nullptr);
}


TEST_CASE("plugin manager release requirements use first-class release metadata rather than provider attributes") {
    symod::PluginManager manager;

    manager.load(SYMOD_ATTRIBUTED_UNVERSIONED_PROVIDER_PLUGIN_PATH);
    auto* provider = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.attributed-unversioned-provider");
    REQUIRE(provider != nullptr);
    REQUIRE(provider->metadata().attributes != nullptr);

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_PLUGIN_VERSION_MIN_NONMATCHING_ATTRIBUTE_PLUGIN_PATH),
        symod::PluginManagerError);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.attributed-unversioned-provider") == provider);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.plugin-version-min-nonmatching-attribute") == nullptr);
}

TEST_CASE("plugin manager enforces an exact first-class plugin release requirement") {
    symod::PluginManager manager;

    manager.load(SYMOD_VALID_PLUGIN_PATH);
    auto* provider = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid");
    REQUIRE(provider != nullptr);

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_PLUGIN_VERSION_EXACT_LOWER_PLUGIN_PATH),
        symod::PluginManagerError);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.plugin-version-exact-lower") == nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == provider);

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_PLUGIN_VERSION_EXACT_HIGHER_PLUGIN_PATH),
        symod::PluginManagerError);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.plugin-version-exact-higher") == nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == provider);

    CHECK_NOTHROW(manager.load(SYMOD_PLUGIN_VERSION_EXACT_MATCH_PLUGIN_PATH));
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.plugin-version-exact-match") != nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == provider);
}


TEST_CASE("plugin manager rejects a dependency whose minimum contract version is not satisfied") {
    symod::PluginManager manager;

    manager.load(SYMOD_CONTRACT_VERSION_PROVIDER_PLUGIN_PATH);
    auto* provider = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-provider");
    REQUIRE(provider != nullptr);
    REQUIRE(provider->metadata().attributes != nullptr);

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_CONTRACT_VERSION_MIN_UNSATISFIED_PLUGIN_PATH),
        symod::PluginManagerError);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-provider") == provider);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-min-unsatisfied") == nullptr);
}

TEST_CASE("plugin manager enforces an exact contract version requirement") {
    symod::PluginManager manager;

    manager.load(SYMOD_CONTRACT_VERSION_PROVIDER_PLUGIN_PATH);
    auto* provider = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-provider");
    REQUIRE(provider != nullptr);

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_CONTRACT_VERSION_EXACT_LOWER_PLUGIN_PATH),
        symod::PluginManagerError);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-exact-lower") == nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-provider") == provider);

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_CONTRACT_VERSION_EXACT_HIGHER_PLUGIN_PATH),
        symod::PluginManagerError);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-exact-higher") == nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-provider") == provider);

    CHECK_NOTHROW(manager.load(SYMOD_CONTRACT_VERSION_EXACT_MATCH_PLUGIN_PATH));
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-exact-match") != nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-provider") == provider);
}

TEST_CASE("plugin manager requires combined plugin and contract version constraints to both match") {
    symod::PluginManager manager;

    manager.load(SYMOD_CONTRACT_VERSION_PROVIDER_PLUGIN_PATH);
    auto* provider = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-provider");
    REQUIRE(provider != nullptr);

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_COMBINED_VERSION_PLUGIN_MISMATCH_PLUGIN_PATH),
        symod::PluginManagerError);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.combined-version-plugin-mismatch") == nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-provider") == provider);

    REQUIRE_THROWS_AS(
        manager.load(SYMOD_COMBINED_VERSION_CONTRACT_MISMATCH_PLUGIN_PATH),
        symod::PluginManagerError);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.combined-version-contract-mismatch") == nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-provider") == provider);

    CHECK_NOTHROW(manager.load(SYMOD_COMBINED_VERSION_MATCH_PLUGIN_PATH));
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.combined-version-match") != nullptr);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-provider") == provider);
}

TEST_CASE("reload rejects a provider replacement that would violate an already loaded dependent version requirement") {
    symod::PluginManager manager;

    manager.load(SYMOD_CONTRACT_VERSION_PROVIDER_PLUGIN_PATH);
    manager.load(SYMOD_COMBINED_VERSION_MATCH_PLUGIN_PATH);

    auto* provider_before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-provider");
    auto* dependent_before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.combined-version-match");
    REQUIRE(provider_before != nullptr);
    REQUIRE(dependent_before != nullptr);
    REQUIRE(provider_before->metadata().name == "SyMod contract-version provider test plugin");
    REQUIRE(provider_before->state() == symod::PluginState::loaded);
    REQUIRE(dependent_before->state() == symod::PluginState::loaded);

    REQUIRE_THROWS_AS(
        manager.reload(
            "symod.test.contract-version-provider",
            SYMOD_RELOAD_REVERSE_DEPENDENT_INCOMPATIBLE_PROVIDER_PLUGIN_PATH),
        symod::PluginManagerError);

    auto* provider_after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-provider");
    auto* dependent_after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.combined-version-match");
    REQUIRE(provider_after != nullptr);
    REQUIRE(dependent_after != nullptr);
    CHECK(provider_after->metadata().id == "symod.test.contract-version-provider");
    CHECK(provider_after->metadata().name == "SyMod contract-version provider test plugin");
    CHECK(provider_after->state() == symod::PluginState::loaded);
    CHECK(dependent_after->metadata().id == "symod.test.combined-version-match");
    CHECK(dependent_after->state() == symod::PluginState::loaded);
}

TEST_CASE("plugin manager reloads a running plugin from a replacement artifact") {
    symod::PluginManager manager;
    manager.load(SYMOD_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.reload");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(before != nullptr);
    REQUIRE(before->metadata().name == "SyMod reload test plugin v1");
    REQUIRE(before->state() == symod::PluginState::running);

    manager.reload("symod.test.reload", SYMOD_RELOAD_V2_PLUGIN_PATH);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(after != nullptr);
    CHECK(after->metadata().id == "symod.test.reload");
    CHECK(after->metadata().name == "SyMod reload test plugin v2");
    CHECK(after->state() == symod::PluginState::running);
}

TEST_CASE("reloading a loaded plugin keeps the replacement loaded without starting it") {
    symod::PluginManager manager;
    manager.load(SYMOD_RELOAD_V1_PLUGIN_PATH);

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(before != nullptr);
    REQUIRE(before->metadata().name == "SyMod reload test plugin v1");
    REQUIRE(before->state() == symod::PluginState::loaded);

    manager.reload("symod.test.reload", SYMOD_RELOAD_V2_PLUGIN_PATH);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod reload test plugin v2");
    CHECK(after->state() == symod::PluginState::loaded);
}

TEST_CASE("reloading a stopped plugin installs a fresh loaded replacement without starting it") {
    symod::PluginManager manager;
    manager.load(SYMOD_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.reload");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(before != nullptr);
    before->stop();
    REQUIRE(before->state() == symod::PluginState::stopped);

    manager.reload("symod.test.reload", SYMOD_RELOAD_V2_PLUGIN_PATH);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod reload test plugin v2");
    CHECK(after->state() == symod::PluginState::loaded);
}

TEST_CASE("reloading an unknown plugin is an idempotent no-op") {
    symod::PluginManager manager;

    CHECK_NOTHROW(manager.reload("symod.test.reload.unknown", "/this/path/must/not/be/opened.so"));
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload.unknown") == nullptr);
}

TEST_CASE("reload preserves the running plugin when the replacement artifact cannot be loaded") {
    symod::PluginManager manager;
    manager.load(SYMOD_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.reload");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(before != nullptr);
    REQUIRE(before->metadata().name == "SyMod reload test plugin v1");
    REQUIRE(before->state() == symod::PluginState::running);

    REQUIRE_THROWS_AS(
        manager.reload("symod.test.reload", "/this/path/must/not/exist/reload-candidate.so"),
        symod::LoadError);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod reload test plugin v1");
    CHECK(after->state() == symod::PluginState::running);
}

TEST_CASE("reload rejects a replacement with a different plugin id without disturbing the running plugin") {
    symod::PluginManager manager;
    manager.load(SYMOD_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.reload");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(before != nullptr);
    REQUIRE(before->state() == symod::PluginState::running);

    REQUIRE_THROWS_AS(manager.reload("symod.test.reload", SYMOD_VALID_PLUGIN_PATH), symod::PluginManagerError);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod reload test plugin v1");
    CHECK(after->state() == symod::PluginState::running);
}

TEST_CASE("reload rejects a replacement whose dependency is missing without disturbing the running plugin") {
    symod::PluginManager manager;
    manager.load(SYMOD_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.reload");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(before != nullptr);
    REQUIRE(before->state() == symod::PluginState::running);

    REQUIRE_THROWS_AS(
        manager.reload("symod.test.reload", SYMOD_RELOAD_MISSING_DEPENDENCY_PLUGIN_PATH),
        symod::PluginManagerError);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod reload test plugin v1");
    CHECK(after->state() == symod::PluginState::running);
}

TEST_CASE("reload rejects an unsatisfied dependency version requirement without disturbing the running plugin") {
    symod::PluginManager manager;
    manager.load(SYMOD_VALID_PLUGIN_PATH);
    manager.load(SYMOD_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.reload");

    auto* provider = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid");
    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(provider != nullptr);
    REQUIRE(before != nullptr);
    REQUIRE(before->state() == symod::PluginState::running);

    REQUIRE_THROWS_AS(
        manager.reload("symod.test.reload", SYMOD_RELOAD_VERSION_MISMATCH_PLUGIN_PATH),
        symod::PluginManagerError);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(after == before);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == provider);
    CHECK(after->metadata().name == "SyMod reload test plugin v1");
    CHECK(after->state() == symod::PluginState::running);
}

TEST_CASE("reload preserves the running plugin when stopping the old plugin fails") {
    symod::PluginManager manager;
    manager.load(SYMOD_RELOAD_FAILING_STOP_V1_PLUGIN_PATH);
    manager.start("symod.test.reload-stop-failure");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload-stop-failure");
    REQUIRE(before != nullptr);
    REQUIRE(before->metadata().name == "SyMod reload stop-failure test plugin v1");
    REQUIRE(before->state() == symod::PluginState::running);

    REQUIRE_THROWS_AS(
        manager.reload("symod.test.reload-stop-failure", SYMOD_RELOAD_STOP_FAILURE_CANDIDATE_PLUGIN_PATH),
        symod::PluginLifecycleError);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload-stop-failure");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod reload stop-failure test plugin v1");
    CHECK(after->state() == symod::PluginState::running);
}

TEST_CASE("reload restores the original running plugin when the replacement fails to start") {
    symod::PluginManager manager;
    manager.load(SYMOD_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.reload");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(before != nullptr);
    REQUIRE(before->metadata().name == "SyMod reload test plugin v1");
    REQUIRE(before->state() == symod::PluginState::running);

    REQUIRE_THROWS_AS(
        manager.reload("symod.test.reload", SYMOD_RELOAD_START_FAILURE_CANDIDATE_PLUGIN_PATH),
        symod::PluginLifecycleError);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod reload test plugin v1");
    CHECK(after->state() == symod::PluginState::running);
}


TEST_CASE("reload rollback does not depend on reopening the original artifact") {
    const std::filesystem::path original_path{SYMOD_RELOAD_V1_PLUGIN_PATH};
    const auto backup_path = original_path.string() + ".rollback-backup";

    struct ArtifactRestore {
        std::filesystem::path original;
        std::filesystem::path backup;
        bool active{false};

        ~ArtifactRestore() {
            if (!active) {
                return;
            }
            std::error_code error;
            std::filesystem::rename(backup, original, error);
        }
    } restore{original_path, backup_path};

    std::filesystem::remove(backup_path);

    symod::PluginManager manager;
    manager.load(original_path);
    manager.start("symod.test.reload");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(before != nullptr);
    REQUIRE(before->metadata().name == "SyMod reload test plugin v1");
    REQUIRE(before->state() == symod::PluginState::running);

    std::filesystem::rename(original_path, backup_path);
    restore.active = true;

    bool replacement_failure_reported = false;
    try {
        manager.reload("symod.test.reload", SYMOD_RELOAD_START_FAILURE_CANDIDATE_PLUGIN_PATH);
    } catch (const symod::PluginLifecycleError&) {
        replacement_failure_reported = true;
    } catch (...) {
        // RED: current rollback attempts to reopen the original artifact and
        // therefore leaks a load failure when that artifact is unavailable.
    }

    std::filesystem::rename(backup_path, original_path);
    restore.active = false;

    CHECK(replacement_failure_reported);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod reload test plugin v1");
    CHECK(after->state() == symod::PluginState::running);
}

TEST_CASE("reload reports a manager-level failure and retains the original plugin when rollback restart fails") {
    struct EnvironmentCleanup {
        ~EnvironmentCleanup() { (void)unsetenv("SYMOD_TEST_FORCE_ROLLBACK_START_FAILURE"); }
    } cleanup;

    (void)unsetenv("SYMOD_TEST_FORCE_ROLLBACK_START_FAILURE");

    symod::PluginManager manager;
    manager.load(SYMOD_RELOAD_ROLLBACK_FAILURE_V1_PLUGIN_PATH);
    manager.start("symod.test.reload-rollback-failure");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload-rollback-failure");
    REQUIRE(before != nullptr);
    REQUIRE(before->metadata().name == "SyMod reload rollback-failure test plugin v1");
    REQUIRE(before->state() == symod::PluginState::running);

    bool manager_error_reported = false;
    try {
        manager.reload("symod.test.reload-rollback-failure", SYMOD_RELOAD_ROLLBACK_FAILURE_CANDIDATE_PLUGIN_PATH);
    } catch (const symod::PluginManagerError&) {
        manager_error_reported = true;
    } catch (const symod::PluginLifecycleError&) {
        // RED: the current implementation leaks the rollback restart failure
        // as a lifecycle error instead of reporting transaction-level failure.
    }

    CHECK(manager_error_reported);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload-rollback-failure");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod reload rollback-failure test plugin v1");
    CHECK(after->state() == symod::PluginState::loaded);
}

TEST_CASE("stateful reload transfers exported state into the replacement before it starts") {
    struct EnvironmentCleanup {
        ~EnvironmentCleanup() { (void)unsetenv("SYMOD_TEST_STATEFUL_RELOAD_IMPORTED_VALUE"); }
    } cleanup;

    (void)unsetenv("SYMOD_TEST_STATEFUL_RELOAD_IMPORTED_VALUE");

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-reload");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(before != nullptr);
    REQUIRE(before->state() == symod::PluginState::running);

    manager.reload_stateful("symod.test.stateful-reload", SYMOD_STATEFUL_RELOAD_V2_PLUGIN_PATH);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod stateful reload test plugin v2");
    CHECK(after->state() == symod::PluginState::running);

    const char* imported = std::getenv("SYMOD_TEST_STATEFUL_RELOAD_IMPORTED_VALUE");
    REQUIRE(imported != nullptr);
    CHECK(std::string_view{imported} == "42");
}

TEST_CASE("stateful reload of an unknown plugin is an idempotent no-op") {
    symod::PluginManager manager;

    CHECK_NOTHROW(manager.reload_stateful("symod.test.stateful-reload.unknown", "/this/path/must/not/be/opened.so"));
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload.unknown") == nullptr);
}

TEST_CASE("stateful reload rejects a replacement with a different plugin id before changing the original") {
    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-reload");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(before != nullptr);

    REQUIRE_THROWS_AS(
        manager.reload_stateful("symod.test.stateful-reload", SYMOD_VALID_PLUGIN_PATH),
        symod::PluginManagerError);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod stateful reload test plugin v1");
    CHECK(after->state() == symod::PluginState::running);
}

TEST_CASE("stateful reload rejects a replacement whose dependency is missing before changing the original") {
    symod::PluginManager manager;
    manager.load(SYMOD_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.reload");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(before != nullptr);

    REQUIRE_THROWS_AS(
        manager.reload_stateful("symod.test.reload", SYMOD_RELOAD_MISSING_DEPENDENCY_PLUGIN_PATH),
        symod::PluginManagerError);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload") == before);
    CHECK(before->metadata().name == "SyMod reload test plugin v1");
    CHECK(before->state() == symod::PluginState::running);
}

TEST_CASE("stateful reload rejects an unsatisfied candidate dependency version before changing the original") {
    symod::PluginManager manager;
    manager.load(SYMOD_VALID_PLUGIN_PATH);
    manager.load(SYMOD_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.reload");

    auto* provider = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid");
    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
    REQUIRE(provider != nullptr);
    REQUIRE(before != nullptr);

    REQUIRE_THROWS_AS(
        manager.reload_stateful("symod.test.reload", SYMOD_RELOAD_VERSION_MISMATCH_PLUGIN_PATH),
        symod::PluginManagerError);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == provider);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload") == before);
    CHECK(before->state() == symod::PluginState::running);
}

TEST_CASE("stateful reload rejects a provider replacement that would violate an already loaded dependent requirement") {
    symod::PluginManager manager;
    manager.load(SYMOD_CONTRACT_VERSION_PROVIDER_PLUGIN_PATH);
    manager.load(SYMOD_COMBINED_VERSION_MATCH_PLUGIN_PATH);

    auto* provider = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-provider");
    auto* dependent = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.combined-version-match");
    REQUIRE(provider != nullptr);
    REQUIRE(dependent != nullptr);

    REQUIRE_THROWS_AS(
        manager.reload_stateful(
            "symod.test.contract-version-provider",
            SYMOD_RELOAD_REVERSE_DEPENDENT_INCOMPATIBLE_PROVIDER_PLUGIN_PATH),
        symod::PluginManagerError);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.contract-version-provider") == provider);
    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.combined-version-match") == dependent);
    CHECK(provider->state() == symod::PluginState::loaded);
    CHECK(dependent->state() == symod::PluginState::loaded);
}

TEST_CASE("stateful reload requires state support from both plugins") {
    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-reload");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(before != nullptr);

    REQUIRE_THROWS_AS(
        manager.reload_stateful("symod.test.stateful-reload", SYMOD_STATEFUL_RELOAD_NO_STATE_V2_PLUGIN_PATH),
        symod::PluginContractError);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload") == before);
    CHECK(before->state() == symod::PluginState::running);
}

TEST_CASE("stateful reload rejects an invalid state API before changing the original") {
    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-reload");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(before != nullptr);

    REQUIRE_THROWS_AS(
        manager.reload_stateful("symod.test.stateful-reload", SYMOD_STATEFUL_RELOAD_INVALID_STATE_API_PLUGIN_PATH),
        symod::PluginContractError);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload") == before);
    CHECK(before->state() == symod::PluginState::running);
}

TEST_CASE("stateful reload reports state export failure before changing the original") {
    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_V2_PLUGIN_PATH);
    manager.start("symod.test.stateful-reload");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(before != nullptr);

    REQUIRE_THROWS_AS(
        manager.reload_stateful("symod.test.stateful-reload", SYMOD_STATEFUL_RELOAD_V2_PLUGIN_PATH),
        symod::PluginLifecycleError);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload") == before);
    CHECK(before->metadata().name == "SyMod stateful reload test plugin v2");
    CHECK(before->state() == symod::PluginState::running);
}

TEST_CASE("stateful reload reports replacement state import failure before changing the original") {
    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-reload");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(before != nullptr);

    REQUIRE_THROWS_AS(
        manager.reload_stateful("symod.test.stateful-reload", SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH),
        symod::PluginLifecycleError);

    CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload") == before);
    CHECK(before->metadata().name == "SyMod stateful reload test plugin v1");
    CHECK(before->state() == symod::PluginState::running);
}

TEST_CASE("stateful reload rejects an incompatible state schema before importing snapshot bytes") {
    struct EnvironmentCleanup {
        ~EnvironmentCleanup() { (void)unsetenv("SYMOD_TEST_STATEFUL_SCHEMA_IMPORT_CALLED"); }
    } cleanup;

    (void)unsetenv("SYMOD_TEST_STATEFUL_SCHEMA_IMPORT_CALLED");

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-reload");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(before != nullptr);
    REQUIRE(before->state() == symod::PluginState::running);

    REQUIRE_THROWS_AS(
        manager.reload_stateful("symod.test.stateful-reload", SYMOD_STATEFUL_RELOAD_SCHEMA_V2_PLUGIN_PATH),
        symod::PluginContractError);

    CHECK(std::getenv("SYMOD_TEST_STATEFUL_SCHEMA_IMPORT_CALLED") == nullptr);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod stateful reload test plugin v1");
    CHECK(after->state() == symod::PluginState::running);
}


TEST_CASE("stateful reload rejects an exporter that reports a snapshot size different from its declared state size") {
    struct EnvironmentCleanup {
        ~EnvironmentCleanup() { (void)unsetenv("SYMOD_TEST_STATEFUL_RELOAD_IMPORTED_VALUE"); }
    } cleanup;

    (void)unsetenv("SYMOD_TEST_STATEFUL_RELOAD_IMPORTED_VALUE");

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_SHORT_WRITE_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-reload");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(before != nullptr);
    REQUIRE(before->state() == symod::PluginState::running);

    REQUIRE_THROWS_AS(
        manager.reload_stateful("symod.test.stateful-reload", SYMOD_STATEFUL_RELOAD_V2_PLUGIN_PATH),
        symod::PluginContractError);

    CHECK(std::getenv("SYMOD_TEST_STATEFUL_RELOAD_IMPORTED_VALUE") == nullptr);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod stateful reload short-write test plugin v1");
    CHECK(after->state() == symod::PluginState::running);
}

TEST_CASE("stateful reload rollback restores the original snapshot before restarting the original plugin") {
    struct EnvironmentCleanup {
        ~EnvironmentCleanup() { (void)unsetenv("SYMOD_TEST_STATEFUL_ROLLBACK_VALUE"); }
    } cleanup;

    (void)unsetenv("SYMOD_TEST_STATEFUL_ROLLBACK_VALUE");

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_ROLLBACK_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-rollback");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-rollback");
    REQUIRE(before != nullptr);
    REQUIRE(before->state() == symod::PluginState::running);
    REQUIRE(std::getenv("SYMOD_TEST_STATEFUL_ROLLBACK_VALUE") != nullptr);
    REQUIRE(std::string_view{std::getenv("SYMOD_TEST_STATEFUL_ROLLBACK_VALUE")} == "42");

    REQUIRE_THROWS_AS(
        manager.reload_stateful(
            "symod.test.stateful-rollback",
            SYMOD_STATEFUL_RELOAD_ROLLBACK_START_FAILURE_CANDIDATE_PLUGIN_PATH),
        symod::PluginLifecycleError);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-rollback");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod stateful rollback test plugin v1");
    CHECK(after->state() == symod::PluginState::running);

    const char* restored = std::getenv("SYMOD_TEST_STATEFUL_ROLLBACK_VALUE");
    REQUIRE(restored != nullptr);
    CHECK(std::string_view{restored} == "42");
}

TEST_CASE("stateful reload reports a manager-level failure and does not restart when rollback snapshot restore fails") {
    struct EnvironmentCleanup {
        ~EnvironmentCleanup() {
            (void)unsetenv("SYMOD_TEST_STATEFUL_ROLLBACK_IMPORT_FAILURE_CALLED");
            (void)unsetenv("SYMOD_TEST_STATEFUL_ROLLBACK_IMPORT_FAILURE_RESTARTED");
        }
    } cleanup;

    (void)unsetenv("SYMOD_TEST_STATEFUL_ROLLBACK_IMPORT_FAILURE_CALLED");
    (void)unsetenv("SYMOD_TEST_STATEFUL_ROLLBACK_IMPORT_FAILURE_RESTARTED");

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_ROLLBACK_IMPORT_FAILURE_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-rollback-import-failure");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-rollback-import-failure");
    REQUIRE(before != nullptr);
    REQUIRE(before->state() == symod::PluginState::running);

    (void)unsetenv("SYMOD_TEST_STATEFUL_ROLLBACK_IMPORT_FAILURE_RESTARTED");

    REQUIRE_THROWS_AS(
        manager.reload_stateful(
            "symod.test.stateful-rollback-import-failure",
            SYMOD_STATEFUL_RELOAD_ROLLBACK_IMPORT_FAILURE_CANDIDATE_PLUGIN_PATH),
        symod::PluginManagerError);

    REQUIRE(std::getenv("SYMOD_TEST_STATEFUL_ROLLBACK_IMPORT_FAILURE_CALLED") != nullptr);
    CHECK(std::getenv("SYMOD_TEST_STATEFUL_ROLLBACK_IMPORT_FAILURE_RESTARTED") == nullptr);

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-rollback-import-failure");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod stateful rollback import-failure original");
    CHECK(after->state() == symod::PluginState::stopped);
}

TEST_CASE("stateful reload supports an empty snapshot") {
    struct EnvironmentCleanup {
        ~EnvironmentCleanup() { (void)unsetenv("SYMOD_TEST_ZERO_STATE_IMPORTED"); }
    } cleanup;

    (void)unsetenv("SYMOD_TEST_ZERO_STATE_IMPORTED");

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_ZERO_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-zero");

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-zero");
    REQUIRE(before != nullptr);
    REQUIRE(before->state() == symod::PluginState::running);

    CHECK_NOTHROW(manager.reload_stateful("symod.test.stateful-zero", SYMOD_STATEFUL_ZERO_V2_PLUGIN_PATH));

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-zero");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod zero-size state plugin v2");
    CHECK(after->state() == symod::PluginState::running);
    REQUIRE(std::getenv("SYMOD_TEST_ZERO_STATE_IMPORTED") != nullptr);
}

TEST_CASE("stateful reload of a loaded plugin preserves non-running semantics") {
    struct EnvironmentCleanup {
        ~EnvironmentCleanup() { (void)unsetenv("SYMOD_TEST_STATEFUL_RELOAD_IMPORTED_VALUE"); }
    } cleanup;

    (void)unsetenv("SYMOD_TEST_STATEFUL_RELOAD_IMPORTED_VALUE");

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH);

    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(before != nullptr);
    REQUIRE(before->state() == symod::PluginState::loaded);

    CHECK_NOTHROW(manager.reload_stateful("symod.test.stateful-reload", SYMOD_STATEFUL_RELOAD_V2_PLUGIN_PATH));

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod stateful reload test plugin v2");
    CHECK(after->state() == symod::PluginState::loaded);
    CHECK(std::getenv("SYMOD_TEST_STATEFUL_RELOAD_IMPORTED_VALUE") == nullptr);
}

TEST_CASE("stateful reload of a stopped plugin installs a fresh loaded replacement without implicit start") {
    struct EnvironmentCleanup {
        ~EnvironmentCleanup() { (void)unsetenv("SYMOD_TEST_STATEFUL_RELOAD_IMPORTED_VALUE"); }
    } cleanup;

    (void)unsetenv("SYMOD_TEST_STATEFUL_RELOAD_IMPORTED_VALUE");

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-reload");
    auto* before = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(before != nullptr);
    before->stop();
    REQUIRE(before->state() == symod::PluginState::stopped);

    CHECK_NOTHROW(manager.reload_stateful("symod.test.stateful-reload", SYMOD_STATEFUL_RELOAD_V2_PLUGIN_PATH));

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(after == before);
    CHECK(after->metadata().name == "SyMod stateful reload test plugin v2");
    CHECK(after->state() == symod::PluginState::loaded);
    CHECK(std::getenv("SYMOD_TEST_STATEFUL_RELOAD_IMPORTED_VALUE") == nullptr);
}


TEST_CASE("plugin manager lifecycle waits for in-flight calls before unload reload and shutdown") {
    using namespace std::chrono_literals;

    SECTION("unload") {
        symod::PluginManager manager;
        manager.load(SYMOD_VALID_PLUGIN_PATH);

        auto lease = manager.try_acquire_call("symod.test.valid");
        REQUIRE(lease.has_value());

        auto operation = std::async(std::launch::async, [&manager] {
            manager.unload("symod.test.valid");
        });

        const auto before_release = operation.wait_for(50ms);
        lease.reset();
        operation.get();

        CHECK(before_release == std::future_status::timeout);
        CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == nullptr);
    }

    SECTION("reload") {
        symod::PluginManager manager;
        manager.load(SYMOD_RELOAD_V1_PLUGIN_PATH);

        auto lease = manager.try_acquire_call("symod.test.reload");
        REQUIRE(lease.has_value());

        auto operation = std::async(std::launch::async, [&manager] {
            manager.reload("symod.test.reload", SYMOD_RELOAD_V2_PLUGIN_PATH);
        });

        const auto before_release = operation.wait_for(50ms);
        lease.reset();
        operation.get();

        CHECK(before_release == std::future_status::timeout);
        auto* replacement = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.reload");
        REQUIRE(replacement != nullptr);
        CHECK(replacement->metadata().name == "SyMod reload test plugin v2");
    }

    SECTION("shutdown") {
        symod::PluginManager manager;
        manager.load(SYMOD_VALID_PLUGIN_PATH);

        auto lease = manager.try_acquire_call("symod.test.valid");
        REQUIRE(lease.has_value());

        auto operation = std::async(std::launch::async, [&manager] {
            manager.shutdown();
        });

        const auto before_release = operation.wait_for(50ms);
        lease.reset();
        operation.get();

        CHECK(before_release == std::future_status::timeout);
        CHECK(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") == nullptr);
    }

    symod::PluginManager empty;
    CHECK_FALSE(empty.try_acquire_call("missing.plugin").has_value());
}

TEST_CASE("plugin manager restores call admission after a failed lifecycle operation") {
    SECTION("unload failure") {
        symod::PluginManager manager;
        manager.load(SYMOD_VALID_PLUGIN_PATH);
        manager.start("symod.test.valid");

        REQUIRE_THROWS_AS(
            manager.unload("symod.test.valid"),
            symod::PluginLifecycleError);

        auto lease = manager.try_acquire_call("symod.test.valid");
        CHECK(lease.has_value());
    }

    SECTION("reload failure") {
        symod::PluginManager manager;
        manager.load(SYMOD_RELOAD_FAILING_STOP_V1_PLUGIN_PATH);
        manager.start("symod.test.reload-stop-failure");

        REQUIRE_THROWS_AS(
            manager.reload(
                "symod.test.reload-stop-failure",
                SYMOD_RELOAD_STOP_FAILURE_CANDIDATE_PLUGIN_PATH),
            symod::PluginLifecycleError);

        auto lease = manager.try_acquire_call("symod.test.reload-stop-failure");
        CHECK(lease.has_value());
    }

    SECTION("stateful reload failure") {
        symod::PluginManager manager;
        manager.load(SYMOD_STATEFUL_RELOAD_ROLLBACK_V1_PLUGIN_PATH);
        manager.start("symod.test.stateful-rollback");

        REQUIRE_THROWS_AS(
            manager.reload_stateful(
                "symod.test.stateful-rollback",
                SYMOD_STATEFUL_RELOAD_ROLLBACK_START_FAILURE_CANDIDATE_PLUGIN_PATH),
            symod::PluginLifecycleError);

        auto lease = manager.try_acquire_call("symod.test.stateful-rollback");
        CHECK(lease.has_value());
    }

    SECTION("shutdown failure") {
        symod::PluginManager manager;
        manager.load(SYMOD_SHUTDOWN_FAILING_B_PLUGIN_PATH);
        manager.start("symod.test.shutdown.failing-b");

        REQUIRE_THROWS_AS(manager.shutdown(), symod::PluginManagerError);

        auto lease = manager.try_acquire_call("symod.test.shutdown.failing-b");
        CHECK(lease.has_value());
    }
}

TEST_CASE("compatibility-aware stateful reload requires a feasible release and state migration plan before execution") {
    struct EnvironmentCleanup {
        ~EnvironmentCleanup() { (void)unsetenv("SYMOD_TEST_STATEFUL_SCHEMA_IMPORT_CALLED"); }
    } cleanup;

    (void)unsetenv("SYMOD_TEST_STATEFUL_SCHEMA_IMPORT_CALLED");

    const auto migrate_schema_1_to_2 = +[](std::span<const std::byte> source, std::vector<std::byte>& destination) -> bool {
        destination.assign(source.begin(), source.end());
        return true;
    };

    const std::array releases{
        symod::PluginVersion{1, 0, 0},
        symod::PluginVersion{2, 0, 0},
    };
    const std::array migrations{
        symod::StateMigrationTransition{
            .from = symod::StateSchemaVersion{1},
            .to = symod::StateSchemaVersion{2},
            .converter = migrate_schema_1_to_2,
        },
    };

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-reload");

    CHECK_NOTHROW(manager.reload_stateful(
        "symod.test.stateful-reload",
        SYMOD_STATEFUL_RELOAD_SCHEMA_V2_PLUGIN_PATH,
        releases,
        migrations));

    auto* after = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-reload");
    REQUIRE(after != nullptr);
    CHECK(after->metadata().release_version == symod::PluginVersion{2, 0, 0});
    CHECK(after->metadata().name == "SyMod stateful reload schema v2 test plugin");
    CHECK(after->state() == symod::PluginState::running);
    REQUIRE(std::getenv("SYMOD_TEST_STATEFUL_SCHEMA_IMPORT_CALLED") != nullptr);
}

TEST_CASE("compatibility-aware stateful reload rejects an infeasible plan before quiescence") {
    const std::array releases{
        symod::PluginVersion{1, 0, 0},
    };
    const std::array<symod::StateMigrationTransition, 0> migrations{};

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-reload");

    auto handle = manager.try_acquire_plugin("symod.test.stateful-reload");
    REQUIRE(handle.has_value());

    auto reload = std::async(std::launch::async, [&] {
        try {
            manager.reload_stateful(
                "symod.test.stateful-reload",
                SYMOD_STATEFUL_RELOAD_SCHEMA_V2_PLUGIN_PATH,
                releases,
                migrations);
            return false;
        } catch (const symod::PluginManagerError&) {
            return true;
        }
    });

    CHECK(reload.wait_for(std::chrono::milliseconds{250}) == std::future_status::ready);
    CHECK(reload.get());
    CHECK(handle.has_value());
}

TEST_CASE("compatibility-aware stateful reload restores call admission after state migration failure") {
    const auto fail_migration = +[](std::span<const std::byte>, std::vector<std::byte>&) -> bool {
        return false;
    };

    const std::array releases{
        symod::PluginVersion{1, 0, 0},
        symod::PluginVersion{2, 0, 0},
    };
    const std::array migrations{
        symod::StateMigrationTransition{
            .from = symod::StateSchemaVersion{1},
            .to = symod::StateSchemaVersion{2},
            .converter = fail_migration,
        },
    };

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-reload");

    REQUIRE_THROWS_AS(
        manager.reload_stateful(
            "symod.test.stateful-reload",
            SYMOD_STATEFUL_RELOAD_SCHEMA_V2_PLUGIN_PATH,
            releases,
            migrations),
        symod::PluginLifecycleError);

    auto handle = manager.try_acquire_plugin("symod.test.stateful-reload");
    REQUIRE(handle.has_value());
    CHECK(handle->get()->state() == symod::PluginState::running);
}

TEST_CASE("compatibility-aware stateful downgrade executes every planned release hop") {
    struct EnvironmentCleanup {
        ~EnvironmentCleanup() {
            (void)unsetenv("SYMOD_TEST_DOWNGRADE_V24_IMPORTED");
            (void)unsetenv("SYMOD_TEST_DOWNGRADE_V23_IMPORTED");
        }
    } cleanup;

    (void)unsetenv("SYMOD_TEST_DOWNGRADE_V24_IMPORTED");
    (void)unsetenv("SYMOD_TEST_DOWNGRADE_V23_IMPORTED");

    const auto copy_state = +[](std::span<const std::byte> source, std::vector<std::byte>& destination) -> bool {
        destination.assign(source.begin(), source.end());
        return true;
    };

    const std::array artifacts{
        symod::PluginReleaseArtifact{symod::PluginVersion{2, 4, 0}, SYMOD_STATEFUL_DOWNGRADE_V24_PLUGIN_PATH},
        symod::PluginReleaseArtifact{symod::PluginVersion{2, 3, 0}, SYMOD_STATEFUL_DOWNGRADE_V23_PLUGIN_PATH},
    };
    const std::array migrations{
        symod::StateMigrationTransition{symod::StateSchemaVersion{3}, symod::StateSchemaVersion{2}, copy_state},
        symod::StateMigrationTransition{symod::StateSchemaVersion{2}, symod::StateSchemaVersion{1}, copy_state},
    };

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_DOWNGRADE_V25_PLUGIN_PATH);
    manager.start("symod.test.stateful-downgrade");

    CHECK_NOTHROW(manager.reload_stateful(
        "symod.test.stateful-downgrade",
        symod::PluginVersion{2, 3, 0},
        artifacts,
        migrations));

    // RED #6: a multi-hop release route is not executable unless the intermediate
    // artifact actually participates in the stateful reload chain.
    REQUIRE(std::getenv("SYMOD_TEST_DOWNGRADE_V24_IMPORTED") != nullptr);
    REQUIRE(std::getenv("SYMOD_TEST_DOWNGRADE_V23_IMPORTED") != nullptr);

    auto handle = manager.try_acquire_plugin("symod.test.stateful-downgrade");
    REQUIRE(handle.has_value());
    CHECK(handle->get()->metadata().release_version == symod::PluginVersion{2, 3, 0});
    CHECK(handle->get()->state() == symod::PluginState::running);
}


TEST_CASE("multi-hop downgrade failure leaves the original plugin running") {
    struct EnvironmentCleanup {
        ~EnvironmentCleanup() {
            (void)unsetenv("SYMOD_TEST_DOWNGRADE_V24_FAIL_IMPORT");
            (void)unsetenv("SYMOD_TEST_DOWNGRADE_V24_IMPORTED");
            (void)unsetenv("SYMOD_TEST_DOWNGRADE_V23_IMPORTED");
        }
    } cleanup;

    (void)setenv("SYMOD_TEST_DOWNGRADE_V24_FAIL_IMPORT", "1", 1);
    (void)unsetenv("SYMOD_TEST_DOWNGRADE_V24_IMPORTED");
    (void)unsetenv("SYMOD_TEST_DOWNGRADE_V23_IMPORTED");

    const auto copy_state = +[](std::span<const std::byte> source, std::vector<std::byte>& destination) -> bool {
        destination.assign(source.begin(), source.end());
        return true;
    };

    const std::array artifacts{
        symod::PluginReleaseArtifact{symod::PluginVersion{2, 4, 0}, SYMOD_STATEFUL_DOWNGRADE_V24_PLUGIN_PATH},
        symod::PluginReleaseArtifact{symod::PluginVersion{2, 3, 0}, SYMOD_STATEFUL_DOWNGRADE_V23_PLUGIN_PATH},
    };
    const std::array migrations{
        symod::StateMigrationTransition{symod::StateSchemaVersion{3}, symod::StateSchemaVersion{2}, copy_state},
        symod::StateMigrationTransition{symod::StateSchemaVersion{2}, symod::StateSchemaVersion{1}, copy_state},
    };

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_DOWNGRADE_V25_PLUGIN_PATH);
    manager.start("symod.test.stateful-downgrade");

    REQUIRE_THROWS_AS(
        manager.reload_stateful(
            "symod.test.stateful-downgrade",
            symod::PluginVersion{2, 3, 0},
            artifacts,
            migrations),
        symod::PluginLifecycleError);

    CHECK(std::getenv("SYMOD_TEST_DOWNGRADE_V23_IMPORTED") == nullptr);

    auto handle = manager.try_acquire_plugin("symod.test.stateful-downgrade");
    REQUIRE(handle.has_value());
    CHECK(handle->get()->metadata().release_version == symod::PluginVersion{2, 5, 0});
    CHECK(handle->get()->state() == symod::PluginState::running);
}

TEST_CASE("artifact-backed stateful reload of an unknown plugin is an idempotent no-op") {
    symod::PluginManager manager;

    CHECK_NOTHROW(manager.reload_stateful(
        "symod.test.missing",
        symod::PluginVersion{2, 3, 0},
        std::span<const symod::PluginReleaseArtifact>{},
        std::span<const symod::StateMigrationTransition>{}));

    CHECK_FALSE(manager.try_acquire_plugin("symod.test.missing").has_value());
}

TEST_CASE("artifact-backed stateful reload treats the current release as an idempotent no-op") {
    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_DOWNGRADE_V25_PLUGIN_PATH);
    manager.start("symod.test.stateful-downgrade");

    CHECK_NOTHROW(manager.reload_stateful(
        "symod.test.stateful-downgrade",
        symod::PluginVersion{2, 5, 0},
        std::span<const symod::PluginReleaseArtifact>{},
        std::span<const symod::StateMigrationTransition>{}));

    auto handle = manager.try_acquire_plugin("symod.test.stateful-downgrade");
    REQUIRE(handle.has_value());
    CHECK(handle->get()->metadata().release_version == symod::PluginVersion{2, 5, 0});
    CHECK(handle->get()->state() == symod::PluginState::running);
}

TEST_CASE("artifact-backed stateful reload rejects an unreachable target release before quiescence") {
    const std::array artifacts{
        symod::PluginReleaseArtifact{symod::PluginVersion{2, 4, 0}, SYMOD_STATEFUL_DOWNGRADE_V24_PLUGIN_PATH},
        symod::PluginReleaseArtifact{symod::PluginVersion{2, 3, 0}, SYMOD_STATEFUL_DOWNGRADE_V23_PLUGIN_PATH},
    };

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_DOWNGRADE_V25_PLUGIN_PATH);
    manager.start("symod.test.stateful-downgrade");

    REQUIRE_THROWS_AS(
        manager.reload_stateful(
            "symod.test.stateful-downgrade",
            symod::PluginVersion{2, 2, 0},
            artifacts,
            std::span<const symod::StateMigrationTransition>{}),
        symod::PluginManagerError);

    auto handle = manager.try_acquire_plugin("symod.test.stateful-downgrade");
    REQUIRE(handle.has_value());
    CHECK(handle->get()->state() == symod::PluginState::running);
}

TEST_CASE("artifact-backed stateful reload validates each artifact release identity") {
    const std::array artifacts{
        symod::PluginReleaseArtifact{symod::PluginVersion{2, 4, 0}, SYMOD_STATEFUL_DOWNGRADE_V23_PLUGIN_PATH},
    };

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_DOWNGRADE_V25_PLUGIN_PATH);

    REQUIRE_THROWS_AS(
        manager.reload_stateful(
            "symod.test.stateful-downgrade",
            symod::PluginVersion{2, 4, 0},
            artifacts,
            std::span<const symod::StateMigrationTransition>{}),
        symod::PluginManagerError);
}

TEST_CASE("artifact-backed multi-hop reload rejects a missing state migration hop") {
    const auto copy_state = +[](std::span<const std::byte> source, std::vector<std::byte>& destination) -> bool {
        destination.assign(source.begin(), source.end());
        return true;
    };
    const std::array artifacts{
        symod::PluginReleaseArtifact{symod::PluginVersion{2, 4, 0}, SYMOD_STATEFUL_DOWNGRADE_V24_PLUGIN_PATH},
        symod::PluginReleaseArtifact{symod::PluginVersion{2, 3, 0}, SYMOD_STATEFUL_DOWNGRADE_V23_PLUGIN_PATH},
    };
    const std::array migrations{
        symod::StateMigrationTransition{symod::StateSchemaVersion{3}, symod::StateSchemaVersion{2}, copy_state},
    };

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_DOWNGRADE_V25_PLUGIN_PATH);
    manager.start("symod.test.stateful-downgrade");

    REQUIRE_THROWS_AS(
        manager.reload_stateful(
            "symod.test.stateful-downgrade",
            symod::PluginVersion{2, 3, 0},
            artifacts,
            migrations),
        symod::PluginManagerError);

    auto handle = manager.try_acquire_plugin("symod.test.stateful-downgrade");
    REQUIRE(handle.has_value());
    CHECK(handle->get()->metadata().release_version == symod::PluginVersion{2, 5, 0});
    CHECK(handle->get()->state() == symod::PluginState::running);
}

TEST_CASE("artifact-backed multi-hop reload restores the original after a later converter failure") {
    const auto copy_state = +[](std::span<const std::byte> source, std::vector<std::byte>& destination) -> bool {
        destination.assign(source.begin(), source.end());
        return true;
    };
    const auto fail_state = +[](std::span<const std::byte>, std::vector<std::byte>&) -> bool { return false; };
    const std::array artifacts{
        symod::PluginReleaseArtifact{symod::PluginVersion{2, 4, 0}, SYMOD_STATEFUL_DOWNGRADE_V24_PLUGIN_PATH},
        symod::PluginReleaseArtifact{symod::PluginVersion{2, 3, 0}, SYMOD_STATEFUL_DOWNGRADE_V23_PLUGIN_PATH},
    };
    const std::array migrations{
        symod::StateMigrationTransition{symod::StateSchemaVersion{3}, symod::StateSchemaVersion{2}, copy_state},
        symod::StateMigrationTransition{symod::StateSchemaVersion{2}, symod::StateSchemaVersion{1}, fail_state},
    };

    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_DOWNGRADE_V25_PLUGIN_PATH);
    manager.start("symod.test.stateful-downgrade");

    REQUIRE_THROWS_AS(
        manager.reload_stateful(
            "symod.test.stateful-downgrade",
            symod::PluginVersion{2, 3, 0},
            artifacts,
            migrations),
        symod::PluginLifecycleError);

    auto handle = manager.try_acquire_plugin("symod.test.stateful-downgrade");
    REQUIRE(handle.has_value());
    CHECK(handle->get()->metadata().release_version == symod::PluginVersion{2, 5, 0});
    CHECK(handle->get()->state() == symod::PluginState::running);
}

TEST_CASE("legacy stateful reload rejects an original plugin without state support") {
    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_NO_STATE_V2_PLUGIN_PATH);

    REQUIRE_THROWS_AS(
        manager.reload_stateful("symod.test.stateful-reload", SYMOD_STATEFUL_RELOAD_V1_PLUGIN_PATH),
        symod::PluginContractError);
}


TEST_CASE("runtime child loading fails closed when the parent trust policy state is unavailable") {
    symod::PluginManager manager;

    manager.load(
        SYMOD_VALID_PLUGIN_PATH,
        symod::TrustRequirement{
            .self_environment = symod::TrustLevel::unsigned_artifact,
            .descendants = symod::TrustLevel::trusted_certificate,
        });

    REQUIRE(symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.valid") != nullptr);
    symod::detail::PluginManagerStateTestAccess::erase_trust_policy_unchecked(manager, "symod.test.valid");

    REQUIRE_THROWS_AS(
        manager.load_child(
            "symod.test.valid",
            SYMOD_VALID_PLUGIN_PATH,
            symod::TrustRequirement{}),
        symod::PluginManagerError);
}

TEST_CASE("planned stateful reload restores original state after candidate start failure") {
    struct Cleanup {
        ~Cleanup() {
            (void)unsetenv("SYMOD_TEST_STATEFUL_ROLLBACK_VALUE");
            (void)unsetenv("SYMOD_TEST_ROLLBACK_FAIL_AFTER_STOP");
            (void)unsetenv("SYMOD_TEST_ROLLBACK_RESTART_FAILURE");
        }
    } cleanup;
    const std::array artifacts{symod::PluginReleaseArtifact{
        symod::PluginVersion{2, 0, 0}, SYMOD_STATEFUL_RELOAD_ROLLBACK_START_FAILURE_CANDIDATE_PLUGIN_PATH}};
    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_ROLLBACK_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-rollback");
    REQUIRE_THROWS_AS(manager.reload_stateful("symod.test.stateful-rollback",
        symod::PluginVersion{2, 0, 0}, artifacts, {}), symod::PluginLifecycleError);
    auto* original = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-rollback");
    REQUIRE(original);
    CHECK(original->state() == symod::PluginState::running);
    CHECK(std::string_view{std::getenv("SYMOD_TEST_STATEFUL_ROLLBACK_VALUE")} == "42");
}

TEST_CASE("planned stateful reload reports a failed original state restore") {
    struct Cleanup {
        ~Cleanup() {
            (void)unsetenv("SYMOD_TEST_STATEFUL_ROLLBACK_IMPORT_FAILURE_CALLED");
            (void)unsetenv("SYMOD_TEST_STATEFUL_ROLLBACK_IMPORT_FAILURE_RESTARTED");
        }
    } cleanup;
    const std::array artifacts{symod::PluginReleaseArtifact{
        symod::PluginVersion{2, 0, 0}, SYMOD_STATEFUL_RELOAD_ROLLBACK_IMPORT_FAILURE_CANDIDATE_PLUGIN_PATH}};
    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_ROLLBACK_IMPORT_FAILURE_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-rollback-import-failure");
    REQUIRE_THROWS_AS(manager.reload_stateful("symod.test.stateful-rollback-import-failure",
        symod::PluginVersion{2, 0, 0}, artifacts, {}), symod::PluginManagerError);
    auto* original = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-rollback-import-failure");
    REQUIRE(original);
    CHECK(original->state() == symod::PluginState::stopped);
    CHECK(manager.rollback_checkpoints().size() == 1);
    CHECK_FALSE(manager.try_acquire_plugin("symod.test.stateful-rollback-import-failure").has_value());
}

TEST_CASE("planned stateful reload reports a failed original restart") {
    struct Cleanup {
        ~Cleanup() {
            (void)unsetenv("SYMOD_TEST_STATEFUL_ROLLBACK_VALUE");
            (void)unsetenv("SYMOD_TEST_ROLLBACK_FAIL_AFTER_STOP");
            (void)unsetenv("SYMOD_TEST_ROLLBACK_RESTART_FAILURE");
        }
    } cleanup;
    const std::array artifacts{symod::PluginReleaseArtifact{
        symod::PluginVersion{2, 0, 0}, SYMOD_STATEFUL_RELOAD_ROLLBACK_START_FAILURE_CANDIDATE_PLUGIN_PATH}};
    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_ROLLBACK_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-rollback");
    REQUIRE(::setenv("SYMOD_TEST_ROLLBACK_FAIL_AFTER_STOP", "1", 1) == 0);
    REQUIRE_THROWS_AS(manager.reload_stateful("symod.test.stateful-rollback",
        symod::PluginVersion{2, 0, 0}, artifacts, {}), symod::PluginManagerError);
    auto* original = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-rollback");
    REQUIRE(original);
    CHECK(original->state() == symod::PluginState::loaded);
    CHECK(manager.rollback_checkpoints().size() == 1);
    CHECK_FALSE(manager.try_acquire_plugin("symod.test.stateful-rollback").has_value());
    CHECK_THROWS_AS(manager.start("symod.test.stateful-rollback"), symod::PluginManagerError);
    (void)unsetenv("SYMOD_TEST_ROLLBACK_RESTART_FAILURE");
    (void)unsetenv("SYMOD_TEST_ROLLBACK_FAIL_AFTER_STOP");
    CHECK_NOTHROW(manager.retry_rollback());
    CHECK(manager.rollback_checkpoints().empty());
    CHECK(original->state() == symod::PluginState::running);
}

TEST_CASE("compatibility-aware reload reports a failed rollback restart") {
    struct Cleanup {
        ~Cleanup() {
            (void)unsetenv("SYMOD_TEST_STATEFUL_ROLLBACK_VALUE");
            (void)unsetenv("SYMOD_TEST_ROLLBACK_FAIL_AFTER_STOP");
            (void)unsetenv("SYMOD_TEST_ROLLBACK_RESTART_FAILURE");
        }
    } cleanup;
    const std::array releases{symod::PluginVersion{1, 0, 0}, symod::PluginVersion{2, 0, 0}};
    symod::PluginManager manager;
    manager.load(SYMOD_STATEFUL_RELOAD_ROLLBACK_V1_PLUGIN_PATH);
    manager.start("symod.test.stateful-rollback");
    REQUIRE(::setenv("SYMOD_TEST_ROLLBACK_FAIL_AFTER_STOP", "1", 1) == 0);
    REQUIRE_THROWS_AS(manager.reload_stateful("symod.test.stateful-rollback",
        SYMOD_STATEFUL_RELOAD_ROLLBACK_START_FAILURE_CANDIDATE_PLUGIN_PATH, releases, {}),
        symod::PluginManagerError);
    auto* original = symod::detail::PluginManagerStateTestAccess::find(manager, "symod.test.stateful-rollback");
    REQUIRE(original);
    CHECK(original->state() == symod::PluginState::loaded);
}
