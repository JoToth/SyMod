#include "service.hpp"
#include "stream.hpp"
#include <symod/plugin_manager.hpp>
#include <array>
#include <charconv>
#include <iostream>
#include <arpa/inet.h>
#include <netinet/in.h>

int main(int argc, char** argv) {
    if (argc != 4) { std::cerr << "usage: client <port> <client-v1.so> <client-v2.so>\n"; return 2; }
    try {
        unsigned port{};
        std::string_view text{argv[1]};
        auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), port);
        if (error != std::errc{} || end != text.data() + text.size() || port == 0 || port > 65535)
            throw std::runtime_error{"invalid port"};
        symod::PluginManager manager;
        constexpr auto id = "symod.example.tcp-client";
        manager.load(argv[2]);
        manager.start(id);
        tcp_demo::Socket connection{::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0)};
        if (connection.fd < 0) throw std::runtime_error{"socket failed"};
        tcp_demo::set_timeout(connection.fd);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = htons(static_cast<unsigned short>(port));
        if (::connect(connection.fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)))
            throw std::runtime_error{"connect failed"};
        tcp_demo::LineReader reader;
        unsigned received = 0;
        auto exchange = [&](std::string_view request, std::string_view expected) {
            tcp_demo::send_line(connection.fd, request);
            auto response = reader.read(connection.fd);
            std::cout << "client sent=" << request << " received=" << response << std::endl;
            const auto numbered = "#" + std::to_string(++received) + " " + std::string{expected};
            if (response != numbered) throw std::runtime_error{"unexpected server response or sequence"};
        };
        auto requests = [&] {
            std::string first, second;
            auto lease = manager.try_acquire_plugin(id);
            if (!lease) throw std::runtime_error{"client plugin unavailable"};
            tcp_demo::LibraryRef library{(*lease)->artifact_path().string()};
            auto next = library.symbol<ClientRequest>("symod_tcp_request");
            const char* a = next(0); const char* b = next(1);
            if (!a || !b) throw std::runtime_error{"missing client requests"};
            first = a; second = b;
            return std::array{first, second};
        };
        auto messages = requests();
        exchange(messages[0], "BAMM");
        exchange(messages[1], "PONG");
        exchange("UPDATE", "UPDATED");
        manager.reload(id, argv[3]);
        {
            auto lease = manager.try_acquire_plugin(id);
            if (!lease || (*lease)->metadata().release_version.major != 2)
                throw std::runtime_error{"client v2 not loaded"};
        }
        messages = requests();
        exchange(messages[0], "BAMMv2");
        exchange(messages[1], "PONGv2");
        exchange("QUIT", "BYE");
        manager.shutdown();
        std::cout << "client PASS connections=1" << std::endl;
        return 0;
    } catch (const std::exception& e) { std::cerr << "client failed: " << e.what() << '\n'; return 1; }
}
