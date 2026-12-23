#include <symod/workers_isolated_admission.hpp>
#include <filesystem>
#include <memory>

int main(int argc, char** argv) try {
    if (argc != 2 || !std::filesystem::is_regular_file(argv[1])) return 1;
    symod::WorkersAdmissionOptions options;
    options.verifier_executable = std::filesystem::absolute(argv[1]);
    symod::WorkersIsolatedAdmission admission{std::move(options)};
    auto artifact = symod::OpenedPluginArtifact::snapshot(std::filesystem::absolute(argv[0]));
    // An unconfigured trust anchor/resolver must fail closed.
    return admission.admit(artifact) == symod::PluginLoadAdmissionDecision::reject ? 0 : 2;
} catch (...) { return 3; }
