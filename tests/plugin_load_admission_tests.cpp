#include <symod/plugin_load_admission.hpp>
#include <symod/plugin_manager.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <memory>
#include <utility>
#include <vector>

namespace {

class RejectingAdmission final : public symod::PluginLoadAdmission {
public:
    symod::PluginLoadAdmissionDecision admit(const symod::OpenedPluginArtifact&) noexcept override {
        called = true;
        return symod::PluginLoadAdmissionDecision::reject;
    }

    bool called{};
};


class SwappingAdmission final : public symod::PluginLoadAdmission {
public:
    SwappingAdmission(std::filesystem::path replacement, std::filesystem::path target)
        : replacement_{std::move(replacement)}, target_{std::move(target)} {}

    symod::PluginLoadAdmissionDecision admit(const symod::OpenedPluginArtifact& artifact) noexcept override {
        saw_original_object = artifact.native_handle() >= 0 && artifact.original_path() == target_;
        saw_sealed_object = artifact.sealed();
        std::error_code error;
        std::filesystem::rename(replacement_, target_, error);
        swapped = !error;
        return symod::PluginLoadAdmissionDecision::allow;
    }

    bool saw_original_object{};
    bool saw_sealed_object{};
    bool swapped{};

private:
    std::filesystem::path replacement_;
    std::filesystem::path target_;
};

} // namespace

TEST_CASE("trust admission rejects an artifact before any plugin executable image is loaded") {
    const auto marker = std::filesystem::temp_directory_path() / "symod-pre-admission-execution.marker";
    std::filesystem::remove(marker);
    REQUIRE(::setenv("SYMOD_TEST_PRE_ADMISSION_MARKER", marker.c_str(), 1) == 0);

    auto admission = std::make_shared<RejectingAdmission>();
    symod::PluginManager manager;
    manager.set_load_admission(admission);

    CHECK_THROWS_AS(manager.load(SYMOD_PRE_ADMISSION_EXECUTION_PLUGIN_PATH), symod::PluginManagerError);
    CHECK(admission->called);
    CHECK_FALSE(std::filesystem::exists(marker));

    CHECK(::unsetenv("SYMOD_TEST_PRE_ADMISSION_MARKER") == 0);
    std::filesystem::remove(marker);
}


TEST_CASE("admitted plugin load is bound to the exact file object opened before pathname replacement") {
    const auto temp = std::filesystem::temp_directory_path();
    const auto target = temp / "symod-toctou-target.so";
    const auto replacement = temp / "symod-toctou-replacement.so";
    const auto marker = temp / "symod-toctou-replacement.marker";

    std::error_code ignored;
    std::filesystem::remove(target, ignored);
    std::filesystem::remove(replacement, ignored);
    std::filesystem::remove(marker, ignored);

    REQUIRE(std::filesystem::copy_file(
        SYMOD_VALID_PLUGIN_PATH, target, std::filesystem::copy_options::overwrite_existing));
    REQUIRE(std::filesystem::copy_file(
        SYMOD_PRE_ADMISSION_EXECUTION_PLUGIN_PATH,
        replacement,
        std::filesystem::copy_options::overwrite_existing));
    REQUIRE(::setenv("SYMOD_TEST_PRE_ADMISSION_MARKER", marker.c_str(), 1) == 0);

    auto admission = std::make_shared<SwappingAdmission>(replacement, target);
    {
        symod::PluginManager manager;
        manager.set_load_admission(admission);
        REQUIRE_NOTHROW(manager.load(target));
    }

    CHECK(admission->saw_original_object);
    CHECK(admission->saw_sealed_object);
    CHECK(admission->swapped);
    CHECK_FALSE(std::filesystem::exists(marker));

    CHECK(::unsetenv("SYMOD_TEST_PRE_ADMISSION_MARKER") == 0);
    std::filesystem::remove(target, ignored);
    std::filesystem::remove(replacement, ignored);
    std::filesystem::remove(marker, ignored);
}

TEST_CASE("opened plugin artifact move assignment closes the replaced descriptor and moved-from access fails closed") {
    auto source = symod::OpenedPluginArtifact::open(SYMOD_VALID_PLUGIN_PATH);
    auto destination = symod::OpenedPluginArtifact::open(SYMOD_VALID_PLUGIN_PATH);

    const int replaced_fd = destination.native_handle();
    REQUIRE(replaced_fd >= 0);

    destination = std::move(source);

    errno = 0;
    CHECK(::fcntl(replaced_fd, F_GETFD) == -1);
    CHECK(errno == EBADF);
    CHECK_THROWS_AS(source.loader_path(), symod::PluginArtifactOpenError);
    CHECK(destination.native_handle() >= 0);
}

namespace {
class RecordingTrustAdmission final : public symod::PluginLoadAdmission {
public:
    symod::PluginLoadAdmissionDecision admit(const symod::OpenedPluginArtifact&) noexcept override {
        return symod::PluginLoadAdmissionDecision::allow;
    }

    symod::PluginLoadAdmissionDecision admit(
        const symod::OpenedPluginArtifact&,
        symod::TrustLevel required_level) noexcept override {
        seen.push_back(required_level);
        return symod::PluginLoadAdmissionDecision::allow;
    }

    std::vector<symod::TrustLevel> seen;
};
} // namespace

TEST_CASE("runtime child loading cannot weaken an inherited descendant trust requirement") {
    auto admission = std::make_shared<RecordingTrustAdmission>();
    symod::PluginManager manager;
    manager.set_load_admission(admission);

    manager.load(
        SYMOD_VALID_PLUGIN_PATH,
        symod::TrustRequirement{
            .self_environment = symod::TrustLevel::unsigned_artifact,
            .descendants = symod::TrustLevel::trusted_certificate,
        });

    manager.load_child(
        "symod.test.valid",
        SYMOD_DEPENDENT_PLUGIN_PATH,
        symod::TrustRequirement{
            .self_environment = symod::TrustLevel::unsigned_artifact,
            .descendants = symod::TrustLevel::unsigned_artifact,
        });

    REQUIRE(admission->seen.size() == 2);
    CHECK(admission->seen[0] == symod::TrustLevel::unsigned_artifact);
    CHECK(admission->seen[1] == symod::TrustLevel::trusted_certificate);
}

TEST_CASE("required trust rejects loading without an admission provider") {
    symod::PluginManager manager;
    CHECK_THROWS_AS(manager.load(SYMOD_VALID_PLUGIN_PATH,
        {symod::TrustLevel::trusted_certificate, symod::TrustLevel::unsigned_artifact}),
        symod::PluginManagerError);
}

namespace {
class ManifestAdmission final : public symod::PluginLoadAdmission {
public:
    symod::AuthenticatedTrustManifest manifest{"symod.test.valid", {2, 4, 0}, {},
        {symod::TrustLevel::signed_artifact, symod::TrustLevel::trusted_certificate}};
    symod::PluginLoadAdmissionDecision admit(const symod::OpenedPluginArtifact&) noexcept override {
        return symod::PluginLoadAdmissionDecision::allow;
    }
    symod::PluginAdmissionResult inspect(
        const symod::OpenedPluginArtifact&, symod::TrustLevel) noexcept override {
        return {symod::PluginLoadAdmissionDecision::allow, manifest};
    }
};
}

TEST_CASE("authenticated manifest metadata must match the loaded plugin") {
    auto admission = std::make_shared<ManifestAdmission>();
    symod::PluginManager manager;
    manager.set_load_admission(admission);
    admission->manifest.plugin_id = "other.plugin";
    CHECK_THROWS_AS(manager.load(SYMOD_VALID_PLUGIN_PATH), symod::PluginManagerError);
    admission->manifest.plugin_id = "symod.test.valid";
    admission->manifest.plugin_version = {2, 4, 1};
    CHECK_THROWS_AS(manager.load(SYMOD_VALID_PLUGIN_PATH), symod::PluginManagerError);
    admission->manifest.plugin_version = {2, 4, 0};
    CHECK_NOTHROW(manager.load(SYMOD_VALID_PLUGIN_PATH));
}
