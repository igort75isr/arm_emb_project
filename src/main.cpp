/**
 * @file main.cpp
 * @brief Entry point of the parking TCP server.
 */
#include <unistd.h>

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

#include "config.h"
#include "logger.h"
#include "request_handler.hpp"
#include "stop_signal.hpp"
#include "tcp_server.hpp"

namespace {

/**
 * @brief Loads the CONFIG file and applies the command line.
 * @throws std::runtime_error when the arguments or the CONFIG file are wrong.
 */
ParkingConfig load_settings(int argc, char **argv)
{
    const std::string usage =
        std::string("Usage: ") + argv[0] + " [-c config-file] [-p port]";
    const char *config_path = nullptr;
    int port = 0;
    int option;
    while ((option = getopt(argc, argv, "c:p:")) != -1) {
        if (option == 'c') {
            config_path = optarg;
        } else if (option != 'p') {
            throw std::runtime_error(usage);
        } else if (!parking_parse_int(optarg, 1, UINT16_MAX, &port)) {
            throw std::runtime_error(std::string("Invalid port: ") + optarg);
        }
    }
    if (optind != argc) {
        throw std::runtime_error(usage);
    }

    ParkingConfig config;
    char error[CONFIG_ERROR_SIZE];
    if (!parking_config_load(config_path, &config, error)) {
        throw std::runtime_error(error);
    }
    if (port != 0) {
        config.port = port;
    }
    return config;
}

}  // namespace

int main(int argc, char **argv)
{
    ParkingConfig config;
    try {
        config = load_settings(argc, argv);
    } catch (const std::runtime_error &error) {
        std::cerr << error.what() << std::endl;
        return EXIT_FAILURE;
    }
    if (!parking_log_open("parking-server", config.log_level, config.log_dir,
                          config.log_to_journal)) {
        perror("open log file");
        return EXIT_FAILURE;
    }

    int exit_code = EXIT_SUCCESS;
    try {
        const parking::StopSignal stop_signal;
        parking::RequestHandler handler;
        parking::TcpServer server(static_cast<uint16_t>(config.port), handler,
                                  stop_signal.fd());
        parking_log(PARKING_LOG_INFO, "server started port=%d", config.port);
        server.run();
        parking_log(PARKING_LOG_INFO, "server stopped");
    } catch (const std::exception &error) {
        parking_log(PARKING_LOG_ERROR, "server failed: %s", error.what());
        exit_code = EXIT_FAILURE;
    }
    parking_log_close();
    return exit_code;
}
