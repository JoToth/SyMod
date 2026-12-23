#include <symod/opened_plugin_artifact.hpp>
#include <symod/shared_library.hpp>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <array>
#include <cstdint>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <string>
#include <utility>

namespace symod {

OpenedPluginArtifact OpenedPluginArtifact::open(const std::filesystem::path& path) {
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        throw LoadError{std::strerror(errno)};
    }
    return OpenedPluginArtifact{fd, path};
}

namespace {
constexpr std::size_t snapshot_limit = 256U * 1024U * 1024U;
constexpr int required_seals = F_SEAL_WRITE | F_SEAL_GROW | F_SEAL_SHRINK | F_SEAL_SEAL;
struct Descriptor {
    int fd;
    ~Descriptor() { if (fd >= 0) ::close(fd); }
};
}

OpenedPluginArtifact OpenedPluginArtifact::snapshot(const std::filesystem::path& path) {
    Descriptor source{::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK)};
    struct stat info{};
    if (source.fd < 0 || ::fstat(source.fd, &info) != 0 || !S_ISREG(info.st_mode) ||
        info.st_size < 0 || static_cast<std::uint64_t>(info.st_size) > snapshot_limit)
        throw PluginArtifactOpenError{"cannot snapshot plugin artifact"};
    Descriptor copy{::memfd_create("symod-plugin", MFD_CLOEXEC | MFD_ALLOW_SEALING)};
    if (copy.fd < 0) throw PluginArtifactOpenError{"cannot create sealed plugin snapshot"};
    std::array<char, 16384> buffer{};
    std::size_t total = 0;
    for (;;) {
        const auto count = ::read(source.fd, buffer.data(), buffer.size());
        if (count < 0 && errno == EINTR) continue;
        if (count < 0) throw PluginArtifactOpenError{"cannot read plugin artifact"};
        if (count == 0) break;
        if (static_cast<std::size_t>(count) > snapshot_limit - total)
            throw PluginArtifactOpenError{"plugin artifact exceeds snapshot limit"};
        total += static_cast<std::size_t>(count);
        ssize_t offset = 0;
        while (offset < count) {
            const auto written = ::write(copy.fd, buffer.data() + offset, static_cast<std::size_t>(count - offset));
            if (written < 0 && errno == EINTR) continue;
            if (written <= 0) throw PluginArtifactOpenError{"cannot write plugin snapshot"};
            offset += written;
        }
    }
    if (::fcntl(copy.fd, F_ADD_SEALS, required_seals) != 0)
        throw PluginArtifactOpenError{"cannot seal plugin snapshot"};
    const int fd = copy.fd;
    copy.fd = -1;
    return OpenedPluginArtifact{fd, path};
}

bool OpenedPluginArtifact::sealed() const noexcept {
    const int seals = ::fcntl(fd_, F_GET_SEALS);
    return seals >= 0 && (seals & required_seals) == required_seals;
}

OpenedPluginArtifact::OpenedPluginArtifact(OpenedPluginArtifact&& other) noexcept
    : fd_{std::exchange(other.fd_, -1)}, original_path_{std::move(other.original_path_)} {}

OpenedPluginArtifact& OpenedPluginArtifact::operator=(OpenedPluginArtifact&& other) noexcept {
    if (this != &other) {
        if (fd_ >= 0) {
            ::close(fd_);
        }
        fd_ = std::exchange(other.fd_, -1);
        original_path_ = std::move(other.original_path_);
    }
    return *this;
}

OpenedPluginArtifact::~OpenedPluginArtifact() noexcept {
    if (fd_ >= 0) {
        ::close(fd_);
    }
}

std::filesystem::path OpenedPluginArtifact::loader_path() const {
    if (fd_ < 0) {
        throw PluginArtifactOpenError{"plugin artifact is not open"};
    }
    return std::filesystem::path{"/proc/self/fd"} / std::to_string(fd_);
}

} // namespace symod
