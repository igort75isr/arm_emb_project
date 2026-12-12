/**
 * @file main.cpp
 * @brief Entry point of the database process.
 *
 * SIGHUP tells the process to read the price update file. SIGTERM and SIGINT stop it
 * after the waiting work is done.
 */
#include <unistd.h>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iostream>

#include "config.h"
#include "database_service.hpp"
#include "logger.h"
#include "pid_file.h"
#include "system_failure.hpp"
#include "unique_fd.hpp"

namespace {

constexpr long kMsPerSecond = 1000;
constexpr long kNsPerMs = 1000000;

/**
 * @brief Blocks the signals that the main loop waits for.
 *
 * This happens before the pid file is locked: from then on the price updater may
 * send SIGHUP, which would otherwise end the process.
 */
sigset_t block_signals()
{
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGHUP);
    sigaddset(&signals, SIGTERM);
    sigaddset(&signals, SIGINT);
    if (sigprocmask(SIG_BLOCK, &signals, nullptr) == -1) {
        parking::throw_errno("sigprocmask");
    }
    return signals;
}

void run(const ParkingConfig &config)
{
    const sigset_t signals = block_signals();
    const parking::UniqueFd pid_file(pid_file_lock(config.pid_file));
    if (!pid_file.valid()) {
        parking::throw_errno(std::string("lock ") + config.pid_file +
                             " (is the database already running?)");
    }
    parking::DatabaseService service(config);
    parking_log(PARKING_LOG_INFO, "database started file=%s", config.db_file);

    const timespec interval = {config.db_sync_interval_ms / kMsPerSecond,
                               config.db_sync_interval_ms % kMsPerSecond * kNsPerMs};
    int received = 0;
    while (received != SIGTERM && received != SIGINT) {
        service.synchronize();
        received = sigtimedwait(&signals, nullptr, &interval);
        if (received == SIGHUP) {
            service.request_price_update();
        }
    }
    service.synchronize();
    parking_log(PARKING_LOG_INFO, "database stopped");
}

}  // namespace

int main(int argc, char **argv)
{
    const bool has_config = argc == 3 && std::strcmp(argv[1], "-c") == 0;
    if (argc != 1 && !has_config) {
        std::cerr << "Usage: " << argv[0] << " [-c config-file]" << std::endl;
        return EXIT_FAILURE;
    }
    ParkingConfig config;
    char error[CONFIG_ERROR_SIZE];
    if (!parking_config_load(has_config ? argv[2] : nullptr, &config, error)) {
        std::cerr << error << std::endl;
        return EXIT_FAILURE;
    }
    if (!parking_log_open("parking-db", config.log_level, config.log_dir,
                          config.log_to_journal)) {
        perror("open log file");
        return EXIT_FAILURE;
    }

    int exit_code = EXIT_SUCCESS;
    try {
        run(config);
    } catch (const std::exception &failure) {
        parking_log(PARKING_LOG_ERROR, "database failed: %s", failure.what());
        exit_code = EXIT_FAILURE;
    }
    parking_log_close();
    return exit_code;
}
