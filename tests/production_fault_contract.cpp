#include <symod/opened_plugin_artifact.hpp>
#include <symod/plugin_manager.hpp>
#ifdef SYMOD_FAULT_OPENSSL
#include <symod/openssl_trust_backend.hpp>
#include <openssl/evp.h>
#endif
#include <cerrno>
#include <cstdarg>
#include <cstdlib>
#include <string>
#include <vector>
#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
enum class Fault { none, growing_file, seal, digest_init, digest_update, digest_final };
thread_local Fault fault = Fault::none;
thread_local unsigned reads = 0;
#define check(value) do { if (!(value)) { std::fprintf(stderr, "fault contract failed at line %d, fault %d\n", __LINE__, static_cast<int>(fault)); std::abort(); } } while (false)
}
extern "C" int __real_fcntl(int, int, ...);
extern "C" ssize_t __real_read(int, void*, size_t);
extern "C" ssize_t __real_write(int, const void*, size_t);
extern "C" int __wrap_fcntl(int fd, int command, ...) {
    if (command == F_GET_SEALS) return __real_fcntl(fd, command);
    va_list args;
    va_start(args, command);
    const int value = va_arg(args, int);
    va_end(args);
    if (command == F_ADD_SEALS && fault == Fault::seal) { errno = EPERM; return -1; }
    return __real_fcntl(fd, command, value);
}
extern "C" ssize_t __wrap_read(int fd, void* data, size_t size) {
    if (fault == Fault::growing_file) {
        // Model a regular file growing after the initial fstat.
        if (reads++ <= (256U * 1024U * 1024U) / size) return static_cast<ssize_t>(size);
        return 0;
    }
    return __real_read(fd, data, size);
}
extern "C" ssize_t __wrap_write(int fd, const void* data, size_t size) {
    if (fault == Fault::growing_file) return static_cast<ssize_t>(size);
    return __real_write(fd, data, size);
}
#ifdef SYMOD_FAULT_OPENSSL
extern "C" int __real_EVP_DigestInit_ex(EVP_MD_CTX*, const EVP_MD*, ENGINE*);
extern "C" int __real_EVP_DigestUpdate(EVP_MD_CTX*, const void*, size_t);
extern "C" int __real_EVP_DigestFinal_ex(EVP_MD_CTX*, unsigned char*, unsigned int*);
extern "C" int __wrap_EVP_DigestInit_ex(EVP_MD_CTX* ctx, const EVP_MD* md, ENGINE* impl) {
    return fault == Fault::digest_init ? 0 : __real_EVP_DigestInit_ex(ctx, md, impl);
}
extern "C" int __wrap_EVP_DigestUpdate(EVP_MD_CTX* ctx, const void* data, size_t size) {
    return fault == Fault::digest_update ? 0 : __real_EVP_DigestUpdate(ctx, data, size);
}
extern "C" int __wrap_EVP_DigestFinal_ex(EVP_MD_CTX* ctx, unsigned char* data, unsigned int* size) {
    return fault == Fault::digest_final ? 0 : __real_EVP_DigestFinal_ex(ctx, data, size);
}
#endif
int main() {
    const char* temp = std::getenv("TMPDIR");
    std::string pattern = std::string(temp && *temp ? temp : "/tmp") + "/symod-fault-XXXXXX";
    std::vector<char> storage(pattern.begin(), pattern.end());
    storage.push_back(0);
    char* path = storage.data();
    int fd = ::mkstemp(path);
    check(fd >= 0);
    check(__real_write(fd, "test", 4) == 4);
    ::close(fd);
    for (auto selected : {Fault::growing_file, Fault::seal}) {
        fault = selected;
        reads = 0;
        bool rejected = false;
        try { auto artifact = symod::OpenedPluginArtifact::snapshot(path); }
        catch (const symod::PluginArtifactOpenError&) { rejected = true; }
        fault = Fault::none;
        check(rejected);
    }
#ifdef SYMOD_FAULT_OPENSSL
    symod::OpenSslArtifactDigestVerifier verifier;
    symod::ArtifactDigest digest{};
    for (auto selected : {Fault::digest_init, Fault::digest_update, Fault::digest_final}) {
        fault = selected;
        auto status = verifier.verify_file(path, digest);
        fault = Fault::none;
        check(status == symod::ArtifactDigestVerificationStatus::verifier_failure);
    }
#endif
    ::unlink(path);
}
