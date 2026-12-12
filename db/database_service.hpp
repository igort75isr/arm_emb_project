/**
 * @file database_service.hpp
 * @brief The work of the database process.
 */
#ifndef PARKING_DATABASE_SERVICE_HPP
#define PARKING_DATABASE_SERVICE_HPP

#include <optional>
#include <string>

#include "config.h"
#include "database.hpp"
#include "shared_memory.hpp"
#include "update_file_reader.hpp"

namespace parking {

/**
 * Keeps the database, the shared memory and the price files in step:
 *  - parking events from shared memory are stored in the database;
 *  - price updates from the update file are applied to the database, then copied to
 *    shared memory and to the price file.
 */
class DatabaseService {
public:
    /** @throws DatabaseError when the database cannot be opened. */
    explicit DatabaseService(const ParkingConfig &config);
    ~DatabaseService();
    DatabaseService(const DatabaseService &) = delete;
    DatabaseService &operator=(const DatabaseService &) = delete;

    /** Makes the next synchronize() read the price update file. */
    void request_price_update() { price_update_requested_ = true; }

    /**
     * @brief Does all waiting work.
     *
     * A failure is logged. The work that failed stays waiting for the next call.
     */
    void synchronize();

private:
    void connect_shared_memory();
    void disconnect_shared_memory();
    void store_events();
    void welcome_server();
    void apply_price_updates();
    void apply_line(const std::string &line);
    void publish_prices();

    const ParkingConfig config_;
    Database database_;
    UpdateFileReader update_file_;
    std::optional<SharedMemory> memory_;
    int64_t known_server_start_ = 0;
    bool price_update_requested_ = true; /**< Updates may wait from before the start. */
    std::string last_failure_;
};

}  // namespace parking

#endif
