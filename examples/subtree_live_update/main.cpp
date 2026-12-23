#include "../context_live_update/context.hpp"
#include <symod/plugin_manager.hpp>
#include <array>
#include <cstring>
#include <dlfcn.h>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
constexpr std::array ids{"tree.A", "tree.B", "tree.C"};
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error{message};
}
bool expand(std::span<const std::byte> in, std::vector<std::byte>& out) {
    if (in.size() != 8 && in.size() != 16) return false;
    out.assign(in.begin(), in.end()); out.resize(in.size() + 8); return true;
}
bool fail_conversion(std::span<const std::byte>, std::vector<std::byte>&) { return false; }
ContextResult call(symod::PluginManager& manager, const char* id, unsigned input) {
    auto lease = manager.try_acquire_plugin(id);
    check(lease.has_value(), "plugin unavailable");
    auto fn = reinterpret_cast<ContextProcess>(lease->find_symbol("tree_process"));
    check(fn != nullptr, "missing service");
    return fn(input);
}
void observe(symod::PluginManager& manager, unsigned version, unsigned count, unsigned sum, unsigned input) {
    for (auto id : ids) {
        auto r = call(manager, id, input);
        check(r.schema == version && r.count == count && (version < 2 || r.sum == sum), "context mismatch");
        std::cout << id << " v" << r.schema << " count=" << r.count;
        if (version >= 2) std::cout << " sum=" << r.sum;
        std::cout << '\n';
    }
}
}
int main(int argc, char** argv) {
    if (argc != 14) { std::cerr << "usage: subtree A1 B1 C1 A2 B2 C2 A3 B3 C3 conflict missing import restore\n"; return 2; }
    try {
        symod::PluginManager manager;
        manager.load(argv[1]); manager.load_child(ids[0], argv[2], {}); manager.load_child(ids[1], argv[3], {});
        const std::vector<symod::PluginVersion> releases{{1,0,0},{2,0,0},{3,0,0}};
        const std::vector<symod::StateMigrationTransition> migrations{{{1},{2},expand},{{2},{3},expand}};
        auto targets = [&](int offset) {
            std::vector<symod::SubtreeReloadTarget> result;
            for (int i = 0; i < 3; ++i) result.push_back({ids[i], argv[offset+i], releases, migrations});
            return result;
        };
        auto v2 = targets(4);
        auto rejected_plan = [&](const auto& plan) {
            try { manager.reload_subtree_stateful(ids[0], plan); }
            catch (const symod::PluginManagerError&) { return true; }
            return false;
        };
        check(rejected_plan(v2), "non-running member accepted");
        manager.start(ids[0]); manager.start(ids[1]); manager.start(ids[2]);
        observe(manager, 1, 1, 0, 7);
        auto same = v2; same[0].artifact = argv[1];
        check(rejected_plan(same), "same release accepted");
        auto conflict = v2; conflict[0].artifact = argv[10];
        check(rejected_plan(conflict), "conflicting activation order accepted");
        auto missing = v2; missing[2].artifact = argv[11];
        check(rejected_plan(missing), "missing dependency accepted");
        auto bad_import = v2; bad_import[2].artifact = argv[12];
        bool import_failed = false;
        try { manager.reload_subtree_stateful(ids[0], bad_import); }
        catch (const symod::PluginLifecycleError&) { import_failed = true; }
        check(import_failed, "failed import accepted");
        auto no_converter = v2;
        no_converter.back().state_transitions.clear();
        bool incompatible = false;
        try { manager.reload_subtree_stateful(ids[0], no_converter); }
        catch (const symod::PluginManagerError&) { incompatible = true; }
        check(incompatible, "missing C migration accepted");
        auto failing = v2;
        failing.back().state_transitions.front().converter = fail_conversion;
        bool conversion_failed = false;
        try { manager.reload_subtree_stateful(ids[0], failing); }
        catch (const symod::PluginLifecycleError&) { conversion_failed = true; }
        check(conversion_failed, "failed C conversion accepted");
        manager.reload_subtree_stateful(ids[0], v2);
        std::cout << "A/B/C v2 committed\n";
        observe(manager, 2, 2, 11, 11);
        auto v3 = targets(7);
        auto incomplete = v3; incomplete.pop_back();
        bool rejected = false;
        try { manager.reload_subtree_stateful(ids[0], incomplete); }
        catch (const symod::PluginManagerError&) { rejected = true; }
        check(rejected, "incomplete plan accepted");
        bool rolled_back = false;
        try { manager.reload_subtree_stateful(ids[0], v3); }
        catch (const symod::PluginLifecycleError&) { rolled_back = true; }
        check(rolled_back, "C v3 should fail");
        std::cout << "C v3 start failed; A/B/C restored to v2\n";
        observe(manager, 2, 3, 16, 5);
        manager.shutdown();
        symod::PluginManager recovery;
        recovery.load(argv[1]); recovery.load_child(ids[0], argv[2], {}); recovery.load_child(ids[1], argv[3], {});
        for (auto id : ids) recovery.start(id);
        auto restore_fault = v2; restore_fault[2].artifact = argv[13];
        recovery.reload_subtree_stateful(ids[0], restore_fault);
        bool restore_failed = false;
        try { recovery.reload_subtree_stateful(ids[0], v3); }
        catch (const symod::PluginManagerError&) { restore_failed = true; }
        check(restore_failed && !recovery.try_acquire_plugin(ids[2]), "rollback failure did not suspend calls");
        check(recovery.rollback_checkpoints().size() == 3, "rollback checkpoints lost");
        std::cout << "rollback failed; 3 checkpoints retained; calls suspended\n";
        bool retry_failed = false;
        try { recovery.retry_rollback(); } catch (const symod::PluginManagerError&) { retry_failed = true; }
        check(retry_failed && recovery.rollback_checkpoints().size() == 3, "failed retry lost checkpoints");
        std::cout << "rollback retry failed; checkpoints retained\n";
        recovery.retry_rollback();
        check(recovery.rollback_checkpoints().empty(), "successful retry retained checkpoints");
        observe(recovery, 2, 1, 5, 5);
        recovery.shutdown();
        std::cout << "CHECKPOINT PASS; retry restored subtree and cleared checkpoints\n";
        std::cout << "SUBTREE PASS\n";
    } catch (const std::exception& e) { std::cerr << "subtree failed: " << e.what() << '\n'; return 1; }
}
