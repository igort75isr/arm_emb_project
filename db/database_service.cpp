/**
 * @file database_service.cpp
 * @brief Implementation of the database process work.
 */
#include "database_service.hpp"

#include <unistd.h>

#include "logger.h"
#include "price_file.hpp"

namespace parking {

DatabaseService::DatabaseService(const ParkingConfig &config)
    : config_(config), database_(config.db_file), update_file_(config.update_file)
{
}

DatabaseService::~DatabaseService()
{
    disconnect_shared_memory();
}

void DatabaseService::synchronize()
{
    try {
        connect_shared_memory();
        if (memory_) {
            // The id is read first: events of that server can only arrive later.
            const int64_t server_start = memory_->server_start_id();
            store_events();
            if (server_start != known_server_start_) {
                welcome_server();
                known_server_start_ = server_start;
            }
        }
        if (price_update_requested_) {
            apply_price_updates();
            price_update_requested_ = false;
        }
        last_failure_.clear();
    } catch (const std::exception &failure) {
        // The same failure repeats on every call, so it is logged only once.
        if (last_failure_ != failure.what()) {
            last_failure_ = failure.what();
            parking_log(PARKING_LOG_ERROR, "synchronization failed, will retry: %s",
                        failure.what());
        }
    }
}

void DatabaseService::connect_shared_memory()
{
    if (memory_ && !memory_->is_current()) {
        store_events();
        disconnect_shared_memory();
        parking_log(PARKING_LOG_INFO, "server stopped, shared memory disconnected");
    }
    if (!memory_) {
        memory_ = SharedMemory::attach(config_.shm_name);
        if (memory_) {
            memory_->set_database_pid(getpid());
            known_server_start_ = 0;
            parking_log(PARKING_LOG_INFO, "shared memory connected");
        }
    }
}

void DatabaseService::disconnect_shared_memory()
{
    if (memory_) {
        memory_->set_database_pid(0);
        memory_.reset();
    }
}

void DatabaseService::store_events()
{
    // Events leave the queue only after the commit, so a failure loses nothing.
    const std::vector<ParkingEvent> events = memory_->events();
    if (events.empty()) {
        return;
    }
    database_.store(events);
    memory_->pop(events.size());
    parking_log(PARKING_LOG_INFO, "parking events stored count=%zu", events.size());
}

/** Prepares for a server that just started. */
void DatabaseService::welcome_server()
{
    const int interrupted =
        database_.interrupt_sessions_before(memory_->server_start_id());
    if (interrupted > 0) {
        parking_log(PARKING_LOG_WARNING,
                    "parking sessions interrupted by a server restart count=%d",
                    interrupted);
    }
    memory_->set_lots(database_.lots());
}

void DatabaseService::apply_price_updates()
{
    try {
        for (const std::string &line : update_file_.read_new_lines()) {
            apply_line(line);
        }
        publish_prices();
    } catch (...) {
        // Lines that were already applied are recognized by their number.
        update_file_.rewind();
        throw;
    }
}

void DatabaseService::apply_line(const std::string &line)
{
    PriceUpdate update;
    if (!price_update_parse(line.c_str(), &update)) {
        parking_log(PARKING_LOG_WARNING, "price update line is not valid: %s",
                    line.c_str());
        return;
    }
    const UpdateResult result = database_.apply(update, config_.max_lots);
    if (result.status == UpdateStatus::AlreadyProcessed) {
        return;
    }
    const bool applied = result.status == UpdateStatus::Applied;
    parking_log(applied ? PARKING_LOG_INFO : PARKING_LOG_WARNING,
                "price update %s seq=%lld operation=%s city=\"%s\" lot=\"%s\"%s%s",
                applied ? "applied" : "rejected", static_cast<long long>(update.seq),
                price_operation_name(update.operation), update.lot.city, update.lot.name,
                applied ? "" : " reason=", result.reason.c_str());
}

/**
 * Updates are marked as published only after shared memory has the new prices, so
 * the price updater never reports a price that the server does not use yet.
 */
void DatabaseService::publish_prices()
{
    const std::vector<ParkingLot> lots = database_.lots();
    if (memory_) {
        memory_->set_lots(lots);
    }
    save_price_file(config_.prices_file, lots);
    database_.mark_updates_published();
}

}  // namespace parking
