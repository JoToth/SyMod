#include <symod/plugin_manager.hpp>
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error{message};
}
const symod::PluginSnapshot& find(const std::vector<symod::PluginSnapshot>& items, std::string_view id) {
    auto it = std::find_if(items.begin(), items.end(), [&](const auto& p) { return p.id == id; });
    if (it == items.end()) throw std::runtime_error{"missing plugin"};
    return *it;
}
void print(const std::vector<symod::PluginSnapshot>& items) {
    for (const auto& p : items) {
        const auto v = p.release_version;
        std::cout << p.id << " v" << v.major << '.' << v.minor << '.' << v.patch
                  << " state=" << (p.state == symod::PluginState::running ? "running" :
                     p.state == symod::PluginState::loaded ? "loaded" : "stopped")
                  << " parent=" << p.parent_id.value_or("-");
        for (const auto& dep : p.dependencies) std::cout << " depends_on=" << dep.id;
        std::cout << '\n';
    }
}
}
int main(int argc, char** argv) {
    if (argc != 4) { std::cerr << "usage: topology <storage.so> <service.so> <worker.so>\n"; return 2; }
    try {
        symod::PluginManager manager;
        check(manager.snapshot().empty(), "empty snapshot");
        manager.load(argv[1]);
        manager.load(argv[2]);
        manager.load_child("demo.service", argv[3], {});
        auto loaded = manager.snapshot();
        check(loaded.size() == 3 && find(loaded, "demo.worker").parent_id == "demo.service",
              "child relationship missing");
        check(find(loaded, "demo.service").dependencies.size() == 1 &&
              find(loaded, "demo.service").dependencies[0].id == "demo.storage", "dependency missing");
        check(find(loaded, "demo.worker").state == symod::PluginState::loaded, "unexpected initial state");
        manager.start("demo.service");
        manager.start("demo.worker");
        auto running = manager.snapshot();
        for (const auto& p : running) check(p.state == symod::PluginState::running, "not running");
        print(running);
        manager.shutdown();
        check(manager.snapshot().empty() && running.size() == 3, "snapshot lifetime");
        manager.load(argv[1]);
        manager.load(argv[2]);
        manager.load_child("demo.service", argv[3], {});
        manager.unload("demo.service");
        auto detached = manager.snapshot();
        check(!find(detached, "demo.worker").parent_id, "child should detach on parent unload");
        manager.shutdown();
        std::cout << "TOPOLOGY PASS; copied snapshot remains valid after shutdown\n";
    } catch (const std::exception& e) { std::cerr << "topology failed: " << e.what() << '\n'; return 1; }
}
