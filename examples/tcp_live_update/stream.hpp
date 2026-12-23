#pragma once
#include <cerrno>
#include <chrono>
#include <cstring>
#include <dlfcn.h>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <unistd.h>

namespace tcp_demo {
struct Socket {
    int fd{-1};
    explicit Socket(int value = -1) : fd(value) {}
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    ~Socket() { if (fd >= 0) ::close(fd); }
};
struct LibraryRef {
    void* handle;
    explicit LibraryRef(const std::string& path) : handle(::dlopen(path.c_str(), RTLD_NOW | RTLD_NOLOAD)) {
        if (!handle) throw std::runtime_error{"plugin library is not loaded"};
    }
    LibraryRef(const LibraryRef&) = delete;
    ~LibraryRef() { ::dlclose(handle); }
    template<class T> T symbol(const char* name) {
        auto result = reinterpret_cast<T>(::dlsym(handle, name));
        if (!result) throw std::runtime_error{std::string{"missing symbol: "} + name};
        return result;
    }
};
inline void send_line(int fd, std::string_view line) {
    if (line.size() > 256 || line.find_first_of("\r\n") != std::string_view::npos)
        throw std::runtime_error{"invalid frame"};
    std::string frame{line};
    frame += '\n';
    std::size_t offset = 0;
    while (offset < frame.size()) {
        auto n = ::send(fd, frame.data() + offset, frame.size() - offset, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) throw std::runtime_error{"socket send failed"};
        offset += static_cast<std::size_t>(n);
    }
}
// Keep unread bytes between calls. TCP may split or combine application frames.
class LineReader {
    std::string pending;
    std::size_t chunk_size;
public:
    explicit LineReader(std::size_t chunk = 512) : chunk_size(chunk) {
        if (chunk == 0 || chunk > 512) throw std::runtime_error{"invalid receive chunk"};
    }
    std::string read(int fd) {
        for (;;) {
            auto end = pending.find('\n');
            if (end != std::string::npos) {
                if (end > 256) throw std::runtime_error{"frame too large"};
                auto line = pending.substr(0, end);
                pending.erase(0, end + 1);
                if (line.find('\0') != std::string::npos || line.find('\r') != std::string::npos)
                    throw std::runtime_error{"invalid frame"};
                return line;
            }
            if (pending.size() > 256) throw std::runtime_error{"frame too large"};
            char buffer[512];
            auto n = ::recv(fd, buffer, chunk_size, 0);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) throw std::runtime_error{"socket closed or receive timed out"};
            pending.append(buffer, static_cast<std::size_t>(n));
        }
    }
};
inline void set_timeout(int fd) {
    timeval timeout{10, 0};
    if (::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) ||
        ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)))
        throw std::runtime_error{"cannot set socket timeout"};
}
}
