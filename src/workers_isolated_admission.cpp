#include <symod/workers_isolated_admission.hpp>
#include <symod/signed_manifest_codec.hpp>
#include <symod/trust_envelope.hpp>
#include "isolation_wire.hpp"
#include <Workers/Workers.hpp>
#include <algorithm>
#include <array>
#include <csignal>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace symod {
struct WorkersIsolatedAdmission::Impl { WorkersAdmissionOptions options; };
WorkersIsolatedAdmission::WorkersIsolatedAdmission(WorkersAdmissionOptions options)
    : impl_(std::make_unique<Impl>(Impl{std::move(options)})) {}
WorkersIsolatedAdmission::~WorkersIsolatedAdmission() = default;
namespace {
struct Fd {
    int fd{-1};
    ~Fd() { if (fd >= 0) ::close(fd); }
};
struct Stop {
    Workers::runtime::LinuxIsolation& isolation;
    Workers::runtime::DomainHandle domain;
    ~Stop() { (void)isolation.stop(domain); }
};
constexpr PluginAdmissionResult rejected{PluginLoadAdmissionDecision::reject, std::nullopt};
}
PluginLoadAdmissionDecision WorkersIsolatedAdmission::admit(const OpenedPluginArtifact& artifact) noexcept {
    return inspect(artifact, TrustLevel::unsigned_artifact).decision;
}
PluginAdmissionResult WorkersIsolatedAdmission::inspect(
    const OpenedPluginArtifact& artifact, TrustLevel required) noexcept {
    try {
        const auto& options = impl_->options;
        if (!artifact.sealed() || !options.envelope_for ||
            !options.verifier_executable.is_absolute() ||
            options.trusted_root_der.empty() || options.trusted_root_der.size() > wire::max_root)
            return rejected;
        auto envelope = options.envelope_for(artifact.original_path());
        if (!envelope) return required == TrustLevel::unsigned_artifact
            ? PluginAdmissionResult{PluginLoadAdmissionDecision::allow, std::nullopt} : rejected;
        auto parsed = parse_trust_envelope(*envelope);
        if (!parsed) return rejected;
        auto manifest = parse_signed_manifest(parsed->manifest);
        if (!manifest) return rejected;
        struct stat st{};
        if (::fstat(artifact.native_handle(), &st) || st.st_size < 0 ||
            static_cast<std::uint64_t>(st.st_size) > wire::max_artifact) return rejected;
        Workers::runtime::Supervisor supervisor;
        using namespace Workers::runtime;
        auto domain = supervisor.create_domain(supervisor.root(), CapabilitySet::of({Capability::create_domain}));
        if (!domain || !supervisor.start_domain(*domain)) return rejected;
        LinuxIsolation isolation(supervisor);
        if (options.delegated_cgroup_root && !isolation.set_delegated_cgroup_root(*options.delegated_cgroup_root))
            return rejected;
        IsolationPolicy policy;
        if (!options.diagnostic_shared_root) policy.enable_private_root();
        if (!options.diagnostic_shared_root) policy.deny_network_egress();
        policy.deny_syscall(SYS_ptrace, EPERM);
        if (options.memory_limit_bytes) policy.restrict_memory_bytes(*options.memory_limit_bytes);
        if (options.process_limit) policy.restrict_process_count(*options.process_limit);
        policy.allow_ipc_fd(3);
        int sockets[2];
        if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets)) return rejected;
        Fd host{sockets[0]}, child{sockets[1]};
        auto launch = isolation.launch(*domain, policy, options.verifier_executable.string(),
                                       {"--ipc-fd=3"}, {{{child.fd, 3}}});
        if (launch.status != LaunchStatus::enforced) return rejected;
        Stop stop{isolation, *domain};
        if (launch.inherited_ipc_fds != std::vector<int>{3}) return rejected;
        ::close(child.fd); child.fd = -1;
        const auto deadline = wire::Clock::now() + std::chrono::seconds(15);
        unsigned char ready = 0;
        if (!wire::transfer(host.fd, &ready, 1, false, deadline) || ready != 'R') return rejected;
        auto send_blob = [&](std::span<const std::byte> b) {
            std::uint64_t n = b.size();
            return wire::number(host.fd, n, true, deadline) &&
                wire::transfer(host.fd, const_cast<std::byte*>(b.data()), b.size(), true, deadline);
        };
        std::uint64_t level = static_cast<unsigned>(required), size = static_cast<std::uint64_t>(st.st_size);
        if (!send_blob(options.trusted_root_der) || !send_blob(*envelope) ||
            !wire::number(host.fd, level, true, deadline) || !wire::number(host.fd, size, true, deadline))
            return rejected;
        std::array<std::byte, 16384> buffer{};
        std::uint64_t offset = 0;
        while (offset < size) {
            auto count = static_cast<std::size_t>(std::min<std::uint64_t>(buffer.size(), size - offset));
            auto n = ::pread(artifact.native_handle(), buffer.data(), count, static_cast<off_t>(offset));
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0 || !wire::transfer(host.fd, buffer.data(), static_cast<std::size_t>(n), true, deadline))
                return rejected;
            offset += static_cast<std::uint64_t>(n);
        }
        unsigned char result = 0;
        if (!wire::transfer(host.fd, &result, 1, false, deadline) || result != 'Y') return rejected;
        return {PluginLoadAdmissionDecision::allow, std::move(manifest)};
    } catch (...) { return rejected; }
}
}
