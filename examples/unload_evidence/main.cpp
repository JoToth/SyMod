#include <symod/plugin_manager.hpp>
#include <symod/plugin_load_admission.hpp>
#include <cerrno>
#include <cstdio>
#include <cstdint>
#include <dlfcn.h>
#include <fstream>
#include <iostream>
#include <link.h>
#include <memory>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <sys/mman.h>
#include <sys/sysmacros.h>
#include <fcntl.h>
#include <unistd.h>

namespace {
constexpr auto id = "demo.unload";
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error{message};
}
struct Identity {
    dev_t device{};
    ino_t inode{};
    std::uintptr_t base{};
};
struct Pipe {
    int fd[2]{-1,-1};
    Pipe() { check(::pipe2(fd, O_CLOEXEC | O_NONBLOCK) == 0, "pipe failed"); }
    ~Pipe() { for (int f : fd) if (f >= 0) ::close(f); }
    std::string drain() const {
        std::string events;
        char buf[64];
        for (;;) {
            auto n = ::read(fd[0], buf, sizeof(buf));
            if (n > 0) events.append(buf, static_cast<std::size_t>(n));
            else if (n < 0 && errno == EINTR) continue;
            else { check(n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK), "pipe read failed"); break; }
        }
        return events;
    }
};
bool kernel_mapping(Identity identity) {
    std::ifstream maps("/proc/self/maps");
    check(maps.good(), "cannot read /proc/self/maps");
    for (std::string line; std::getline(maps, line);) {
        unsigned major_number{}, minor_number{};
        unsigned long long inode{};
        if (std::sscanf(line.c_str(), "%*lx-%*lx %*4s %*lx %x:%x %llu",
                        &major_number, &minor_number, &inode) == 3 &&
            major_number == major(identity.device) && minor_number == minor(identity.device) &&
            inode == identity.inode) return true;
    }
    check(!maps.bad(), "cannot read complete maps");
    return false;
}
bool loader_image(std::uintptr_t base) {
    std::pair<std::uintptr_t, bool> query{base, false};
    ::dl_iterate_phdr([](dl_phdr_info* info, std::size_t, void* data) {
        auto& q = *static_cast<std::pair<std::uintptr_t, bool>*>(data);
        if (static_cast<std::uintptr_t>(info->dlpi_addr) == q.first) { q.second = true; return 1; }
        return 0;
    }, &query);
    return query.second;
}
std::uintptr_t configure(symod::PluginManager& manager, int fd) {
    auto lease = manager.try_acquire_plugin(id);
    check(lease.has_value(), "cannot acquire probe");
    auto symbol = lease->find_symbol("symod_probe_set_fd");
    check(symbol != nullptr, "missing probe symbol");
    Dl_info info{};
    check(::dladdr(symbol, &info) != 0 && info.dli_fbase, "dladdr failed");
    reinterpret_cast<void (*)(int)>(symbol)(fd);
    return reinterpret_cast<std::uintptr_t>(info.dli_fbase);
}
struct SealedCapture final : symod::PluginLoadAdmission {
    Identity identity;
    symod::PluginLoadAdmissionDecision admit(const symod::OpenedPluginArtifact& artifact) noexcept override {
        struct stat st{};
        if (::fstat(artifact.native_handle(), &st) != 0) return symod::PluginLoadAdmissionDecision::reject;
        identity.device = st.st_dev;
        identity.inode = st.st_ino;
        return symod::PluginLoadAdmissionDecision::allow;
    }
};
void mapped(Identity i) {
    unsigned char residency{};
    const auto page_size = ::sysconf(_SC_PAGESIZE);
    check(page_size > 0 && ::mincore(reinterpret_cast<void*>(i.base),
          static_cast<std::size_t>(page_size), &residency) == 0, "kernel rejected mapped page");
    check(i.inode != 0 && i.base != 0 && kernel_mapping(i) && loader_image(i.base),
          "image missing from kernel maps or loader");
}
void unmapped(Identity i) {
    unsigned char residency{};
    const auto page_size = ::sysconf(_SC_PAGESIZE);
    check(page_size > 0, "cannot determine page size");
    errno = 0;
    const auto result = ::mincore(reinterpret_cast<void*>(i.base),
                                  static_cast<std::size_t>(page_size), &residency);
    // The address may already have been reused for an unrelated mapping.
    // mincore reports address residency, not the identity of the old image.
    check(result == 0 || (result == -1 && errno == ENOMEM), "cannot query former base page");
    check(!kernel_mapping(i), "kernel still reports a mapping for the artifact");
    check(!loader_image(i.base), "loader still reports the image");
}
void verify_reused_address(Identity i) {
    const auto page_size = ::sysconf(_SC_PAGESIZE);
    check(page_size > 0, "cannot determine page size");
    // Never replace an existing mapping. EEXIST means the address was
    // already reused, which also exercises the identity-based check.
    void* page = ::mmap(reinterpret_cast<void*>(i.base), static_cast<std::size_t>(page_size),
        PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (page == MAP_FAILED) {
        check(errno == EEXIST, "cannot reserve former base page");
        unmapped(i);
        return;
    }
    // Some older kernels ignore MAP_FIXED_NOREPLACE and return another address.
    try {
        if (page == reinterpret_cast<void*>(i.base)) unmapped(i);
    } catch (...) {
        ::munmap(page, static_cast<std::size_t>(page_size));
        throw;
    }
    check(::munmap(page, static_cast<std::size_t>(page_size)) == 0, "cannot release test page");
}
void ordinary(const char* path) {
    struct stat st{};
    check(::stat(path, &st) == 0, "stat failed");
    Identity identity{st.st_dev, st.st_ino, 0};
    Pipe events;
    symod::PluginManager first, second;
    first.load(path); first.start(id);
    identity.base = configure(first, events.fd[1]);
    second.load(path); second.start(id);
    check(configure(second, events.fd[1]) == identity.base, "owners did not share the same image");
    mapped(identity);
    std::cout << "file image: loader present, kernel mappings present\n";
    first.shutdown();
    check(events.drain() == "S", "first owner unexpectedly destroyed image");
    check(first.snapshot().empty(), "first manager retained plugin");
    mapped(identity);
    std::cout << "first unload: stop observed, image retained by second owner\n";
    second.shutdown();
    check(events.drain() == "SU", "final stop or DSO destructor missing");
    check(second.snapshot().empty(), "second manager retained plugin");
    unmapped(identity);
    verify_reused_address(identity);
    std::cout << "last unload: destructor observed, loader absent, kernel mappings absent\n";
    symod::PluginManager loaded;
    loaded.load(path);
    identity.base = configure(loaded, events.fd[1]);
    mapped(identity);
    loaded.unload(id);
    check(events.drain() == "U", "explicit unload did not destroy the image");
    unmapped(identity);
    std::cout << "explicit unload of loaded image: loader and mappings absent\n";
}
void sealed(const char* path) {
    Pipe events;
    auto capture = std::make_shared<SealedCapture>();
    symod::PluginManager manager;
    manager.set_load_admission(capture);
    manager.load(path); manager.start(id);
    capture->identity.base = configure(manager, events.fd[1]);
    mapped(capture->identity);
    manager.shutdown();
    check(events.drain() == "SU", "sealed image destructor missing");
    check(manager.snapshot().empty(), "sealed plugin retained");
    unmapped(capture->identity);
    std::cout << "sealed memfd unload: destructor observed, loader absent, kernel mappings absent\n";
}
}
int main(int argc, char** argv) {
    if (argc != 2) { std::cerr << "usage: unload-evidence plugin.so\n"; return 2; }
    try {
        ordinary(argv[1]);
        sealed(argv[1]);
        std::cout << "UNLOAD EVIDENCE PASS\n";
    } catch (const std::exception& e) { std::cerr << "unload evidence failed: " << e.what() << '\n'; return 1; }
}
