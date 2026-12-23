#include "stream.hpp"
#include <cstdlib>
namespace {
void check(bool condition) { if (!condition) std::abort(); }
}
int main() {
    int pair[2];
    check(::socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    tcp_demo::Socket a{pair[0]}, b{pair[1]};
    tcp_demo::send_line(a.fd, "BIMM");
    tcp_demo::send_line(a.fd, "PING");
    tcp_demo::LineReader fragmented{1};
    check(fragmented.read(b.fd) == "BIMM");
    check(fragmented.read(b.fd) == "PING");
    tcp_demo::send_line(a.fd, "BAMM");
    tcp_demo::send_line(a.fd, "PONG");
    tcp_demo::LineReader combined;
    check(combined.read(b.fd) == "BAMM");
    check(combined.read(b.fd) == "PONG");
}
