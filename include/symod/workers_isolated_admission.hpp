#pragma once
#include <symod/plugin_load_admission.hpp>
#include <functional>
#include <memory>
#include <vector>

namespace symod {
// Configuration and trust anchor must come from the trusted host. The helper
// executable and the matching Workers installation must be protected from writes.
struct WorkersAdmissionOptions {
    std::filesystem::path verifier_executable;
    std::vector<std::byte> trusted_root_der;
    // nullopt denotes an absent envelope. Exceptions and malformed data reject.
    std::function<std::optional<std::vector<std::byte>>(const std::filesystem::path&)> envelope_for;
    std::optional<std::string> delegated_cgroup_root;
    std::optional<std::uint64_t> memory_limit_bytes;
    std::optional<std::uint64_t> process_limit;
    // Test environments without mount namespaces only. Provides no filesystem isolation.
    bool diagnostic_shared_root{false};
};

class WorkersIsolatedAdmission final : public PluginLoadAdmission {
public:
    explicit WorkersIsolatedAdmission(WorkersAdmissionOptions options);
    ~WorkersIsolatedAdmission() override;
    WorkersIsolatedAdmission(const WorkersIsolatedAdmission&) = delete;
    WorkersIsolatedAdmission& operator=(const WorkersIsolatedAdmission&) = delete;
    [[nodiscard]] PluginLoadAdmissionDecision admit(const OpenedPluginArtifact&) noexcept override;
    [[nodiscard]] PluginAdmissionResult inspect(const OpenedPluginArtifact&, TrustLevel) noexcept override;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
