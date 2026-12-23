#include <catch2/catch_test_macros.hpp>

#include <symod/plugin_manager.hpp>

#include <string_view>

namespace {

template <typename Manager>
concept HasRawFind = requires(Manager& manager, const Manager& const_manager, std::string_view id) {
    manager.find(id);
    const_manager.find(id);
};

} // namespace

TEST_CASE("plugin manager does not expose raw pointer lookup") {
    CHECK_FALSE(HasRawFind<symod::PluginManager>);
}
