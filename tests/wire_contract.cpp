#include "../src/isolation_wire.hpp"
#include <cstdlib>
#include <unistd.h>

namespace {
enum class Fault { none, interrupted, again, failure, timeout };
Fault poll_fault{}, send_fault{}, recv_fault{};
bool inject(Fault& fault) {
    const auto selected = fault;
    fault = Fault::none;
    switch (selected) {
    case Fault::interrupted: errno = EINTR; return true;
    case Fault::again: errno = EAGAIN; return true;
    case Fault::failure: errno = EBADF; return true;
    default: return false;
    }
}
void check(bool value) { if (!value) std::abort(); }
}
extern "C" int __real_poll(pollfd*, nfds_t, int);
extern "C" ssize_t __real_send(int, const void*, size_t, int);
extern "C" ssize_t __real_recv(int, void*, size_t, int);
extern "C" int __wrap_poll(pollfd* f, nfds_t n, int timeout) {
    if (poll_fault == Fault::timeout) { poll_fault = Fault::none; return 0; }
    if (inject(poll_fault)) return -1;
    return __real_poll(f, n, timeout);
}
extern "C" ssize_t __wrap_send(int fd, const void* p, size_t n, int flags) {
    if (inject(send_fault)) return -1;
    return __real_send(fd, p, n, flags);
}
extern "C" ssize_t __wrap_recv(int fd, void* p, size_t n, int flags) {
    if (inject(recv_fault)) return -1;
    return __real_recv(fd, p, n, flags);
}
int main() {
    using namespace symod::wire;
    int pair[2];
    check(::socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    auto deadline = [] { return Clock::now() + std::chrono::seconds(2); };
    unsigned char byte = 42, received = 0;
    check(!transfer(pair[0], &byte, 1, true, Clock::now() - std::chrono::seconds(1)));
    poll_fault = Fault::timeout;
    check(!transfer(pair[0], &byte, 1, true, deadline()));
    poll_fault = Fault::failure;
    check(!transfer(pair[0], &byte, 1, true, deadline()));
    poll_fault = Fault::interrupted;
    send_fault = Fault::again;
    check(transfer(pair[0], &byte, 1, true, deadline()));
    recv_fault = Fault::interrupted;
    check(transfer(pair[1], &received, 1, false));
    check(received == byte);
    send_fault = Fault::interrupted;
    check(transfer(pair[0], &byte, 1, true));
    recv_fault = Fault::again;
    check(transfer(pair[1], &received, 1, false, deadline()));
    check(transfer(pair[0], &byte, 1, true));
    recv_fault = Fault::failure;
    check(!transfer(pair[1], &received, 1, false, deadline()));
    check(transfer(pair[1], &received, 1, false));
    std::uint64_t number_value = 7, decoded = 0;
    check(number(pair[0], number_value, true));
    check(number(pair[1], decoded, false) && decoded == 7);
    std::vector<std::byte> blob;
    number_value = 0;
    check(number(pair[0], number_value, true));
    check(!receive_blob(pair[1], blob, 8));
    number_value = 9;
    check(number(pair[0], number_value, true));
    check(!receive_blob(pair[1], blob, 8));
    check(!number(pair[0], number_value, true, Clock::now() - std::chrono::seconds(1)));
    ::close(pair[0]);
    check(!transfer(pair[1], &received, 1, false));
    ::close(pair[1]);
}
