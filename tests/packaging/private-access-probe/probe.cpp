#include <symod/plugin_manager.hpp>
#include <cstddef>

namespace symod::detail {
struct PluginManagerStateTestAccess final {
    static std::size_t plugin_count(const PluginManager& manager) {
        return manager.plugins.size();
    }
};
}

int main() {
    symod::PluginManager manager;
    return symod::detail::PluginManagerStateTestAccess::plugin_count(manager) == 0 ? 0 : 1;
}
