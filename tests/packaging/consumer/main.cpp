#include <symod/plugin_manager.hpp>
#include <symod/plugin_version.hpp>

int main() {
  symod::PluginManager manager;
  const symod::PluginVersion version{1, 2, 3};
  (void)manager;
  return version.major == 1 ? 0 : 1;
}
