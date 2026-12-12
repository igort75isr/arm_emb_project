/**
 * @file main.cpp
 * @brief Entry point of the parking TCP server.
 */
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>

#include "request_handler.hpp"
#include "tcp_server.hpp"

namespace {

constexpr uint16_t kDefaultPort = 5000;
constexpr int kDecimal = 10;

/** @throws std::invalid_argument when the arguments are not `[-p port]`. */
uint16_t parse_port(int argc, char **argv)
{
    if (argc == 1) {
        return kDefaultPort;
    }
    if (argc != 3 || std::strcmp(argv[1], "-p") != 0) {
        throw std::invalid_argument(std::string("Usage: ") + argv[0] + " [-p port]");
    }
    char *end = nullptr;
    errno = 0;
    const long port = std::strtol(argv[2], &end, kDecimal);
    if (errno == ERANGE || end == argv[2] || *end != '\0' || port < 1 ||
        port > UINT16_MAX) {
        throw std::invalid_argument(std::string("Invalid port: ") + argv[2]);
    }
    return static_cast<uint16_t>(port);
}

}  // namespace

int main(int argc, char **argv)
{
    try {
        const uint16_t port = parse_port(argc, argv);
        parking::RequestHandler handler;
        parking::TcpServer server(port, handler);
        std::cout << "Parking TCP server listening on port " << port << std::endl;
        server.run();
    } catch (const std::exception &error) {
        std::cerr << error.what() << std::endl;
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
