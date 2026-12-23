#pragma once
#include <array>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <poll.h>
#include <span>
#include <sys/socket.h>
#include <vector>

namespace symod::wire {
inline constexpr std::uint64_t max_artifact = 256ULL * 1024 * 1024;
inline constexpr std::size_t max_root = 32768, max_envelope = 65536;
using Clock = std::chrono::steady_clock;
inline bool transfer(int fd, void* data, std::size_t size, bool send_data,
                     Clock::time_point deadline = Clock::time_point::max()) noexcept {
    auto* p = static_cast<unsigned char*>(data);
    while (size) {
        if (deadline != Clock::time_point::max()) {
            auto ms = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
            if (ms <= 0) return false;
            pollfd f{fd, static_cast<short>(send_data ? POLLOUT : POLLIN), 0};
            const int r = ::poll(&f, 1, static_cast<int>(ms));
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0) return false;
        }
        int flags = MSG_DONTWAIT | (send_data ? MSG_NOSIGNAL : 0);
        // The helper uses a blocking socket with no deadline.
        if (deadline == Clock::time_point::max()) flags &= ~MSG_DONTWAIT;
        auto n = send_data ? ::send(fd, p, size, flags) : ::recv(fd, p, size, flags);
        if (n < 0 && (errno == EINTR || (deadline != Clock::time_point::max() &&
                                        (errno == EAGAIN || errno == EWOULDBLOCK)))) continue;
        if (n <= 0) return false;
        p += n; size -= static_cast<std::size_t>(n);
    }
    return true;
}
inline bool number(int fd, std::uint64_t& value, bool sending,
                   Clock::time_point deadline = Clock::time_point::max()) noexcept {
    std::array<unsigned char, 8> bytes{};
    if (sending) for (unsigned i = 0; i < 8; ++i) bytes[7-i] = (value >> (i*8)) & 255;
    if (!transfer(fd, bytes.data(), bytes.size(), sending, deadline)) return false;
    if (!sending) { value = 0; for (auto b : bytes) value = (value << 8) | b; }
    return true;
}
inline bool receive_blob(int fd, std::vector<std::byte>& data, std::size_t limit) {
    std::uint64_t n = 0;
    if (!number(fd, n, false) || n == 0 || n > limit) return false;
    data.resize(static_cast<std::size_t>(n));
    return transfer(fd, data.data(), data.size(), false);
}
}
