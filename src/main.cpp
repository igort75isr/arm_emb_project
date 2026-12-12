/**
 * @file main.cpp
 * @brief Entry point of the parking TCP server.
 */
#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

#include "config.h"
#include "logger.h"
#include "price_file.hpp"
#include "request_handler.hpp"
#include "session_id_source.hpp"
#include "shared_memory.hpp"
#include "stop_signal.hpp"
#include "tcp_server.hpp"
#include "utc_time.h"

namespace {

/** Keeps new ids above those of versions that used microseconds as ids. */
constexpr int64_t kFirstIdsPerMs = 1000;
constexpr std::chrono::milliseconds kDrainPollInterval{20};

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

/**
 * @brief Waits until the database has read all events, then removes the memory.
 *
 * Without a running database, or after the timeout, the memory stays so that the
 * events are stored later.
 */
void release_shared_memory(const parking::SharedMemory &memory,
                           std::chrono::milliseconds timeout)
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (memory.event_count() > 0 && memory.database_running() &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(kDrainPollInterval);
    }
    const size_t waiting = memory.event_count();
    if (waiting == 0) {
        memory.remove();
    } else {
        parking_log(PARKING_LOG_WARNING,
                    "parking events wait in shared memory for the database count=%zu",
                    waiting);
    }
}

void serve(const ParkingConfig &config)
{
    const parking::StopSignal stop_signal;
    parking::SharedMemory memory = parking::SharedMemory::create(
        config.shm_name, static_cast<size_t>(config.shm_size_bytes),
        static_cast<uint32_t>(config.max_lots));
    memory.set_lots(parking::load_price_file(config.prices_file));
    // The clock only gives the very first id; later ids continue from the file.
    parking::SessionIdSource session_ids(config.session_id_file,
                                         parking_now_ms() * kFirstIdsPerMs);
    parking::RequestHandler handler(memory, session_ids, config.currency);
    parking::TcpServer server(static_cast<uint16_t>(config.port), handler,
                              stop_signal.fd());
    parking_log(PARKING_LOG_INFO, "server started port=%d", config.port);
    server.run();
    release_shared_memory(memory,
                          std::chrono::milliseconds(config.shutdown_timeout_ms));
    parking_log(PARKING_LOG_INFO, "server stopped");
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
        serve(config);
    } catch (const std::exception &error) {
        parking_log(PARKING_LOG_ERROR, "server failed: %s", error.what());
        exit_code = EXIT_FAILURE;
    }
    parking_log_close();
    return exit_code;
}
