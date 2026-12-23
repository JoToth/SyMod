#include "service.hpp"
#include "stream.hpp"
#include <symod/plugin_manager.hpp>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <cstdint>
#include <limits>
#include <netinet/in.h>
#include <arpa/inet.h>

int main(int argc, char** argv) {
    if (argc != 4) { std::cerr << "usage: server <port-file> <v1.so> <v2.so>\n"; return 2; }
    try {
        symod::PluginManager manager;
        constexpr auto id = "symod.example.tcp-server";
        manager.load(argv[2]);
        manager.start(id);
        tcp_demo::Socket listener{::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0)};
        if (listener.fd < 0) throw std::runtime_error{"socket failed"};
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = 0;
        if (::bind(listener.fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) ||
            ::listen(listener.fd, 1)) throw std::runtime_error{"bind/listen failed"};
        socklen_t size = sizeof(address);
        if (::getsockname(listener.fd, reinterpret_cast<sockaddr*>(&address), &size))
            throw std::runtime_error{"getsockname failed"};
        // Publish only after listen succeeds.
        auto temporary = std::string{argv[1]} + ".tmp";
        { std::ofstream out(temporary); out << ntohs(address.sin_port) << '\n'; out.close();
          if (!out) throw std::runtime_error{"cannot write port file"}; }
        std::filesystem::rename(temporary, argv[1]);
        std::cout << "server listening port=" << ntohs(address.sin_port) << std::endl;
        pollfd ready{listener.fd, POLLIN, 0};
        if (::poll(&ready, 1, 15000) <= 0) throw std::runtime_error{"accept timed out"};
        tcp_demo::Socket connection{::accept4(listener.fd, nullptr, nullptr, SOCK_CLOEXEC)};
        if (connection.fd < 0) throw std::runtime_error{"accept failed"};
        tcp_demo::set_timeout(connection.fd);
        // No further accept calls. The host owns this socket across plugin reloads.
        std::cout << "server accepted connection=1" << std::endl;
        tcp_demo::LineReader reader;
        unsigned version = 1;
        // Count every complete request frame on this connection, including controls.
        // The host owns the connection, so the sequence survives plugin replacement.
        std::uint64_t received = 0;
        auto respond = [&](const std::string& response) {
            tcp_demo::send_line(connection.fd, "#" + std::to_string(received) + " " + response);
        };
        const std::array releases{symod::PluginVersion{1,0,0}, symod::PluginVersion{2,0,0}};
        for (;;) {
            auto request = reader.read(connection.fd);
            if (received == std::numeric_limits<std::uint64_t>::max())
                throw std::runtime_error{"request counter exhausted"};
            ++received;
            if (request == "UPDATE") {
                if (version != 1) throw std::runtime_error{"duplicate update"};
                manager.reload_stateful(id, argv[3], releases, {});
                version = 2;
                respond("UPDATED");
                std::cout << "server updated v1 -> v2; same connection" << std::endl;
            } else if (request == "QUIT") {
                respond("BYE");
                break;
            } else {
                std::string response;
                {
                    auto lease = manager.try_acquire_plugin(id);
                    if (!lease) throw std::runtime_error{"server plugin unavailable"};
                    tcp_demo::LibraryRef library{(*lease)->artifact_path().string()};
                    auto reply = library.symbol<ServerReply>("symod_tcp_reply");
                    const char* result = reply(request.c_str());
                    if (!result) throw std::runtime_error{"null reply"};
                    response = result;
                }
                respond(response);
                std::cout << "server request=" << request << " response=" << response << std::endl;
            }
        }
        manager.shutdown();
        std::cout << "server PASS accepted=1" << std::endl;
        return 0;
    } catch (const std::exception& e) { std::cerr << "server failed: " << e.what() << '\n'; return 1; }
}
