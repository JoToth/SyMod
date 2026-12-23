#include "context.hpp"
#include <symod/plugin_manager.hpp>
#include <algorithm>
#include <array>
#include <cstring>
#include <dlfcn.h>
#include <iostream>
#include <span>
#include <stdexcept>
#include <vector>

namespace {
constexpr auto id = "symod.example.context";
bool expand(std::span<const std::byte> source, std::vector<std::byte>& destination) {
    if (source.size() != 8 && source.size() != 16) return false;
    destination.assign(source.begin(), source.end());
    destination.resize(source.size() + 8, std::byte{0});
    return true;
}
bool shrink(std::span<const std::byte> source, std::vector<std::byte>& destination) {
    if (source.size() != 16) return false;
    destination.assign(source.begin(), source.begin() + 8);
    return true;
}
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error{message};
}
ContextResult process(symod::PluginManager& manager, unsigned version, unsigned input) {
    auto lease = manager.try_acquire_plugin(id);
    check(lease && (*lease)->metadata().release_version.major == version, "unexpected version");
    void* library = dlopen((*lease)->artifact_path().c_str(), RTLD_NOW | RTLD_NOLOAD);
    check(library != nullptr, "library unavailable");
    auto call = reinterpret_cast<ContextProcess>(dlsym(library, "symod_context_process"));
    if (!call) { dlclose(library); throw std::runtime_error{"missing service"}; }
    auto result = call(input);
    dlclose(library);
    check(result.schema == version, "unexpected context schema");
    std::cout << "v" << version << " input=" << input << " count=" << result.count;
    if (result.schema >= 2) std::cout << " sum=" << result.sum;
    if (result.schema >= 3) std::cout << " max=" << result.maximum;
    std::cout << '\n';
    return result;
}
}
int main(int argc, char** argv) {
    if (argc != 4) { std::cerr << "usage: context_demo <v1.so> <v2.so> <failing-v3.so>\n"; return 2; }
    try {
        const std::array releases{symod::PluginVersion{1,0,0}, symod::PluginVersion{2,0,0},
                                  symod::PluginVersion{3,0,0}};
        const std::array migrations{
            symod::StateMigrationTransition{{1},{2},expand},
            symod::StateMigrationTransition{{2},{3},expand},
            symod::StateMigrationTransition{{2},{1},shrink}};
        symod::PluginManager manager;
        manager.load(argv[1]); manager.start(id);
        auto a = process(manager, 1, 7);
        check(a.count == 1, "v1 count");
        manager.reload_stateful(id, argv[2], releases, migrations);
        std::cout << "v1 -> v2 committed; added sum initialized to zero\n";
        auto b = process(manager, 2, 11);
        check(b.count == 2 && b.sum == 11, "v2 migration");
        bool failed = false;
        try { manager.reload_stateful(id, argv[3], releases, migrations); }
        catch (const symod::PluginLifecycleError&) { failed = true; }
        check(failed, "v3 must fail at start");
        std::cout << "v3 start failed; rollback to v2\n";
        auto c = process(manager, 2, 5);
        check(c.count == 3 && c.sum == 16, "rollback lost state");
        manager.reload_stateful(id, argv[1], releases, migrations);
        std::cout << "v2 -> v1 committed; sum discarded\n";
        auto d = process(manager, 1, 9);
        check(d.count == 4, "downgrade lost count");
        manager.shutdown();
        std::cout << "CONTEXT PASS\n";
    } catch (const std::exception& e) { std::cerr << "context demo failed: " << e.what() << '\n'; return 1; }
}
