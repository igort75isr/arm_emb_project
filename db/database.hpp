/**
 * @file database.hpp
 * @brief The SQLite database with parking prices and customer records.
 */
#ifndef PARKING_DATABASE_HPP
#define PARKING_DATABASE_HPP

#include <memory>
#include <string>
#include <vector>

#include "parking_event.hpp"
#include "price_update.h"
#include "sqlite_handle.hpp"

namespace parking {

enum class UpdateStatus { Applied, Rejected, AlreadyProcessed };

/** Result of one price update. */
struct UpdateResult {
    UpdateStatus status;
    std::string reason; /**< Why the update was rejected. */
};

/** Reads and writes the database. Every function throws DatabaseError on failure. */
class Database {
public:
    /**
     * @brief Opens the database and creates missing tables.
     * @param path Database file; created when missing.
     */
    explicit Database(const std::string &path);

    /**
     * @brief Applies one change to the prices table, at most once.
     *
     * The change and its result are stored in one transaction. A change whose
     * number was processed before has no effect.
     *
     * @param update The change.
     * @param max_lots Largest allowed number of lots.
     */
    UpdateResult apply(const PriceUpdate &update, int max_lots);

    /** Marks all processed updates as visible to the server. */
    void mark_updates_published();

    /** @return All parking lots, ordered by city and name. */
    std::vector<ParkingLot> lots() const;

    /**
     * @brief Stores events in one transaction.
     *
     * Storing an event again changes nothing. An end event never changes a completed
     * session or a session of another customer. An event that conflicts with a stored
     * session is logged and kept in the table conflicting_events, so it is not lost and
     * does not hold up the events after it.
     */
    void store(const std::vector<ParkingEvent> &events);

    /**
     * @brief Ends sessions that a server restart left active.
     * @param session_id Sessions with a smaller id are interrupted.
     * @return Number of interrupted sessions.
     */
    int interrupt_sessions_before(int64_t session_id);

private:
    struct Closer {
        void operator()(sqlite3 *connection) const { sqlite3_close(connection); }
    };

    void store_event(const ParkingEvent &event);
    void keep_conflicting_event(const ParkingEvent &event);

    /** @return The reason why the change is not possible, or an empty text. */
    std::string change_lot(const PriceUpdate &update, int max_lots);
    bool lot_exists(const ParkingLot &lot) const;

    std::unique_ptr<sqlite3, Closer> connection_;
};

}  // namespace parking

#endif
