#include "../context_live_update/context.hpp"
#include "audit.hpp"
#include <symod/plugin_manager.hpp>
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
class StartAudit {
public:
    StartAudit() {
        check_pipe();
        const char* old = std::getenv("SYMOD_MASS_AUDIT_FD");
        if (old) { had_old = true; old_value = old; }
        const auto value = std::to_string(fd[1]);
        if (::setenv("SYMOD_MASS_AUDIT_FD", value.c_str(), 1) != 0) {
            ::close(fd[0]); ::close(fd[1]);
            throw std::runtime_error{"cannot set audit descriptor"};
        }
    }
    ~StartAudit() {
        if (had_old) ::setenv("SYMOD_MASS_AUDIT_FD", old_value.c_str(), 1);
        else ::unsetenv("SYMOD_MASS_AUDIT_FD");
        ::close(fd[0]); ::close(fd[1]);
    }
    StartAudit(const StartAudit&) = delete;
    StartAudit& operator=(const StartAudit&) = delete;
    std::vector<MassStartEvent> drain() const {
        std::vector<unsigned char> bytes;
        unsigned char buffer[4096];
        for (;;) {
            const auto n = ::read(fd[0], buffer, sizeof(buffer));
            if (n > 0) bytes.insert(bytes.end(), buffer, buffer + n);
            else if (n < 0 && errno == EINTR) continue;
            else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
            else throw std::runtime_error{"audit pipe read failed"};
        }
        if (bytes.size() % sizeof(MassStartEvent)) throw std::runtime_error{"partial audit record"};
        std::vector<MassStartEvent> events(bytes.size() / sizeof(MassStartEvent));
        if (!bytes.empty()) std::memcpy(events.data(), bytes.data(), bytes.size());
        return events;
    }
private:
    void check_pipe() {
        if (::pipe2(fd, O_CLOEXEC | O_NONBLOCK) != 0) throw std::runtime_error{"cannot create audit pipe"};
    }
    int fd[2]{-1,-1};
    bool had_old = false;
    std::string old_value;
};
std::string event_id(const MassStartEvent& event) {
    const auto* end = static_cast<const char*>(std::memchr(event.id, '\0', sizeof(event.id)));
    if (!end) throw std::runtime_error{"unterminated audit id"};
    return {event.id, end};
}
struct Node {
    std::string id, parent;
    std::filesystem::path v1, v2, v3;
};
void check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error{message};
}
std::vector<Node> read_nodes(const char* path) {
    std::ifstream in(path);
    check(in.good(), "cannot open plugin manifest");
    std::vector<Node> nodes;
    for (std::string line; std::getline(in, line);) {
        std::vector<std::string> fields;
        std::size_t begin = 0;
        for (;;) {
            auto end = line.find('\t', begin);
            fields.push_back(line.substr(begin, end - begin));
            if (end == std::string::npos) break;
            begin = end + 1;
        }
        check(fields.size() == 5, "invalid manifest line");
        nodes.push_back({fields[0], fields[1], fields[2], fields[3], fields[4]});
    }
    check(nodes.size() == 40, "expected 40 nodes");
    return nodes;
}
bool expand(std::span<const std::byte> in, std::vector<std::byte>& out) {
    if (in.size() != 8 && in.size() != 16) return false;
    out.assign(in.begin(), in.end());
    out.resize(in.size() + 8);
    return true;
}
ContextResult probe(symod::PluginManager& manager, const std::string& id, unsigned input = 0, bool process = false) {
    auto lease = manager.try_acquire_plugin(id);
    check(lease.has_value(), "cannot acquire " + id);
    if (process) {
        auto fn = reinterpret_cast<ContextProcess>(lease->find_symbol("mass_process"));
        check(fn != nullptr, "missing process " + id);
        return fn(input);
    }
    auto fn = reinterpret_cast<ContextResult (*)()>(lease->find_symbol("mass_peek"));
    check(fn != nullptr, "missing probe " + id);
    return fn();
}
std::vector<symod::PluginSnapshot> check_tree(
    symod::PluginManager& manager, const std::vector<Node>& nodes, unsigned version) {
    auto snapshot = manager.snapshot();
    check(snapshot.size() == nodes.size(), "tree size changed");
    for (const auto& node : nodes) {
        auto it = std::find_if(snapshot.begin(), snapshot.end(), [&](const auto& p) { return p.id == node.id; });
        check(it != snapshot.end() && it->release_version.major == version &&
              it->state == symod::PluginState::running, "wrong release or state: " + node.id);
        check(node.parent == "-" ? !it->parent_id.has_value() :
              it->parent_id && *it->parent_id == node.parent, "wrong parent: " + node.id);
    }
    return snapshot;
}
const symod::PluginSnapshot& find_snapshot(const std::vector<symod::PluginSnapshot>& tree, const std::string& id) {
    auto it = std::find_if(tree.begin(), tree.end(), [&](const auto& p) { return p.id == id; });
    if (it == tree.end()) throw std::runtime_error{"missing snapshot: " + id};
    return *it;
}
}
int main(int argc, char** argv) {
    if (argc != 2) { std::cerr << "usage: mass-demo plugins.tsv\n"; return 2; }
    try {
        const std::string report_path = std::string{argv[1]} + ".evidence.tsv";
        const std::string starts_path = std::string{argv[1]} + ".starts.tsv";
        // Truncate old reports before running so a failed run cannot leave stale PASS evidence.
        std::ofstream report(report_path, std::ios::trunc);
        std::ofstream starts(starts_path, std::ios::trunc);
        check(report.good() && starts.good(), "cannot open evidence files");
        const auto nodes = read_nodes(argv[1]);
        StartAudit audit;
        symod::PluginManager manager;
        for (const auto& n : nodes) {
            if (n.parent == "-") manager.load(n.v1);
            else manager.load_child(n.parent, n.v1, {});
            manager.start(n.id);
        }
        check_tree(manager, nodes, 1);
        for (unsigned i = 0; i < nodes.size(); ++i)
            check(probe(manager, nodes[i].id, i + 1, true).count == 1, "v1 state mismatch");
        std::cout << "v1 running; 40 nodes, depth 4\n";
        const std::vector<symod::PluginVersion> releases{{1,0,0},{2,0,0},{3,0,0}};
        const std::vector<symod::StateMigrationTransition> migrations{{{1},{2},expand},{{2},{3},expand}};
        auto targets = [&](unsigned version) {
            std::vector<symod::SubtreeReloadTarget> result;
            for (const auto& n : nodes) result.push_back({n.id, version == 2 ? n.v2 : n.v3, releases, migrations});
            return result;
        };
        manager.reload_subtree_stateful(nodes.front().id, targets(2));
        check_tree(manager, nodes, 2);
        for (unsigned i = 0; i < nodes.size(); ++i) {
            auto initial = probe(manager, nodes[i].id);
            check(initial.schema == 2 && initial.count == 1 && initial.sum == 0, "v2 migration failed");
            auto result = probe(manager, nodes[i].id, i + 1, true);
            check(result.count == 2 && result.sum == i + 1, "v2 process failed");
        }
        std::vector<ContextResult> before, after, resumed;
        for (const auto& node : nodes) before.push_back(probe(manager, node.id));
        const auto before_tree = check_tree(manager, nodes, 2);
        std::cout << "v2 committed; all 40 states preserved\n";
        bool failed = false;
        try { manager.reload_subtree_stateful(nodes.front().id, targets(3)); }
        catch (const symod::PluginLifecycleError&) { failed = true; }
        check(failed, "expected ABBC v3 startup failure");
        const auto events = audit.drain();
        const auto failure = std::find_if(events.begin(), events.end(), [](const auto& e) { return !e.success; });
        check(failure != events.end(), "no v3 startup failure recorded");
        const auto failed_id = event_id(*failure);
        check(failed_id == "mass.A.B.B.C", "unexpected failing node: " + failed_id);
        check(std::next(failure) == events.end(), "startup continued after failure");
        check(events.size() <= nodes.size(), "too many startup events");
        for (std::size_t i = 0; i < events.size(); ++i) {
            check(event_id(events[i]) == nodes[i].id && events[i].version == 3 &&
                  events[i].success == (i + 1 != events.size()),
                  "unexpected startup event at index " + std::to_string(i));
        }
        const auto after_tree = check_tree(manager, nodes, 2);
        check(manager.rollback_checkpoints().empty(), "unexpected pending rollback");
        for (unsigned i = 0; i < nodes.size(); ++i) {
            auto restored = probe(manager, nodes[i].id);
            after.push_back(restored);
            check(restored.schema == before[i].schema && restored.count == before[i].count &&
                  restored.sum == before[i].sum && restored.maximum == before[i].maximum,
                  "snapshot changed across rollback: " + nodes[i].id);
            check(restored.schema == 2 && restored.count == 2 && restored.sum == i + 1,
                  "rollback state mismatch: " + nodes[i].id);
            auto result = probe(manager, nodes[i].id, 1, true);
            check(result.schema == 2 && result.count == 3 && result.sum == i + 2,
                  "resume failed: " + nodes[i].id);
            resumed.push_back(result);
        }
        manager.shutdown();
        starts << "sequence\tplugin_id\tversion\tstart_succeeded\n";
        for (std::size_t i = 0; i < events.size(); ++i)
            starts << i + 1 << '\t' << event_id(events[i]) << '\t' << unsigned(events[i].version)
                   << '\t' << unsigned(events[i].success) << '\n';
        report << "plugin_id\tparent\tbefore_release\tbefore_running\tbefore_schema\tbefore_count\tbefore_sum\tbefore_max"
                  "\tafter_release\tafter_running\tafter_schema\tafter_count\tafter_sum\tafter_max"
                  "\tresumed_schema\tresumed_count\tresumed_sum\tresumed_max\n";
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            const auto& b = before[i]; const auto& a = after[i]; const auto& r = resumed[i];
            const auto& bt = find_snapshot(before_tree, nodes[i].id);
            const auto& at = find_snapshot(after_tree, nodes[i].id);
            report << nodes[i].id << '\t' << nodes[i].parent
                   << '\t' << bt.release_version.major << '\t' << (bt.state == symod::PluginState::running)
                   << '\t' << b.schema << '\t' << b.count << '\t' << b.sum << '\t' << b.maximum
                   << '\t' << at.release_version.major << '\t' << (at.state == symod::PluginState::running)
                   << '\t' << a.schema << '\t' << a.count << '\t' << a.sum << '\t' << a.maximum
                   << '\t' << r.schema << '\t' << r.count << '\t' << r.sum << '\t' << r.maximum << '\n';
        }
        report.flush(); starts.flush();
        check(report.good() && starts.good(), "cannot write evidence files");
        std::cout << "v3 failed at " << failed_id << "; " << after.size() << " v2 states verified\n";
        std::cout << "MASS UPDATE PASS; " << resumed.size() << " nodes resumed\n"
                  << "State evidence: " << report_path << "\nStart evidence: " << starts_path << '\n';
    } catch (const std::exception& e) { std::cerr << "mass update failed: " << e.what() << '\n'; return 1; }
}
