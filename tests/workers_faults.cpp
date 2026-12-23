#include "workers_faults.hpp"
#include <cerrno>
#include <sys/socket.h>
#include <unistd.h>
namespace symod_test { thread_local WorkersFault workers_fault = WorkersFault::none; }
extern "C" int __real_socketpair(int, int, int, int*);
extern "C" ssize_t __real_send(int, const void*, size_t, int);
extern "C" ssize_t __real_pread(int, void*, size_t, off_t);
extern "C" int __wrap_socketpair(int domain, int type, int protocol, int* sockets) {
    if (symod_test::workers_fault == symod_test::WorkersFault::socket_pair) { errno = EMFILE; return -1; }
    return __real_socketpair(domain, type, protocol, sockets);
}
extern "C" ssize_t __wrap_send(int fd, const void* data, size_t size, int flags) {
    if (symod_test::workers_fault == symod_test::WorkersFault::send_data) { errno = EPIPE; return -1; }
    return __real_send(fd, data, size, flags);
}
extern "C" ssize_t __wrap_pread(int fd, void* data, size_t size, off_t offset) {
    if (symod_test::workers_fault == symod_test::WorkersFault::read_artifact) { errno = EIO; return -1; }
    return __real_pread(fd, data, size, offset);
}
