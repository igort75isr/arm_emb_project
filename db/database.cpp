/**
 * @file database.cpp
 * @brief Implementation of the parking database.
 */
#include "database.hpp"

#include <array>
#include <optional>

#include "logger.h"
#include "utc_time.h"

namespace parking {
namespace {

/** How long to wait while the price updater reads the database. */
constexpr int kBusyTimeoutMs = 5000;

constexpr const char *kSchema = R"sql(
CREATE TABLE IF NOT EXISTS prices (
    lot_id           INTEGER PRIMARY KEY,
    city             TEXT    NOT NULL,
    lot_name         TEXT    NOT NULL,
    center_lat       REAL    NOT NULL CHECK (center_lat BETWEEN -90 AND 90),
    center_lon       REAL    NOT NULL CHECK (center_lon BETWEEN -180 AND 180),
    radius_m         REAL    NOT NULL CHECK (radius_m > 0),
    price_per_minute INTEGER NOT NULL CHECK (price_per_minute >= 0),
    updated_at       TEXT    NOT NULL,
    UNIQUE (city, lot_name)
);
CREATE TABLE IF NOT EXISTS customer_data (
    session_id       INTEGER PRIMARY KEY,
    customer_id      TEXT    NOT NULL,
    latitude         REAL    NOT NULL,
    longitude        REAL    NOT NULL,
    city             TEXT    NOT NULL,
    lot_name         TEXT    NOT NULL,
    price_per_minute INTEGER NOT NULL,
    started_at       TEXT    NOT NULL,
    ended_at         TEXT,
    duration_sec     INTEGER,
    fee              INTEGER,
    status           TEXT    NOT NULL
                     CHECK (status IN ('ACTIVE', 'COMPLETED', 'INTERRUPTED'))
);
CREATE INDEX IF NOT EXISTS customer_data_status ON customer_data (status);
CREATE TABLE IF NOT EXISTS conflicting_events (
    session_id       INTEGER NOT NULL,
    event            TEXT    NOT NULL CHECK (event IN ('START', 'END')),
    customer_id      TEXT    NOT NULL,
    latitude         REAL    NOT NULL,
    longitude        REAL    NOT NULL,
    city             TEXT    NOT NULL,
    lot_name         TEXT    NOT NULL,
    price_per_minute INTEGER NOT NULL,
    started_at       TEXT    NOT NULL,
    ended_at         TEXT,
    duration_sec     INTEGER,
    fee              INTEGER,
    received_at      TEXT    NOT NULL
);
-- The same event can arrive again after a crash. NULL values never count as equal.
CREATE UNIQUE INDEX IF NOT EXISTS conflicting_events_once ON conflicting_events (
    session_id, event, customer_id, started_at, IFNULL(ended_at, ''),
    IFNULL(duration_sec, 0), IFNULL(fee, 0)
);
CREATE TABLE IF NOT EXISTS price_updates (
    seq          INTEGER PRIMARY KEY,
    operation    TEXT    NOT NULL,
    city         TEXT    NOT NULL,
    lot_name     TEXT    NOT NULL,
    status       TEXT    NOT NULL CHECK (status IN ('APPLIED', 'REJECTED')),
    reason       TEXT    NOT NULL,
    processed_at TEXT    NOT NULL,
    published    INTEGER NOT NULL DEFAULT 0
);
)sql";

std::string utc_text(int64_t time_ms)
{
    std::array<char, UTC_TIME_SIZE> text{};
    parking_format_utc(time_ms, text.data());
    return text.data();
}

template <typename T>
std::optional<T> when(bool given, T value)
{
    return given ? std::optional<T>(value) : std::nullopt;
}

void copy_name(char (&target)[LOT_NAME_SIZE], const std::string &name)
{
    if (!parking_lot_set_name(target, name.c_str())) {
        throw DatabaseError("invalid name in prices table: " + name);
    }
}

}  // namespace

Database::Database(const std::string &path)
{
    sqlite3 *connection = nullptr;
    const int result = sqlite3_open(path.c_str(), &connection);
    connection_.reset(connection);
    if (result != SQLITE_OK) {
        throw DatabaseError("cannot open database " + path + ": " +
                            sqlite3_errmsg(connection));
    }
    sqlite3_busy_timeout(connection, kBusyTimeoutMs);
    execute(connection, kSchema);
}

bool Database::lot_exists(const ParkingLot &lot) const
{
    return Statement(connection_.get(),
                     "SELECT 1 FROM prices WHERE city = ? AND lot_name = ?")
        .bind(std::string(lot.city))
        .bind(std::string(lot.name))
        .step();
}

std::string Database::change_lot(const PriceUpdate &update, int max_lots)
{
    const ParkingLot &lot = update.lot;
    const std::string city = lot.city;
    const std::string name = lot.name;
    const bool exists = lot_exists(lot);
    const std::string now = utc_text(parking_now_ms());

    if (update.operation != PRICE_ADD && !exists) {
        return "parking lot does not exist";
    }
    switch (update.operation) {
    case PRICE_ADD: {
        if (exists) {
            return "parking lot already exists";
        }
        Statement count(connection_.get(), "SELECT COUNT(*) FROM prices");
        count.step();
        if (count.integer(0) >= max_lots) {
            return "parking lot limit reached (max_lots in the CONFIG file)";
        }
        Statement(connection_.get(),
                  "INSERT INTO prices (city, lot_name, center_lat, center_lon, "
                  "radius_m, price_per_minute, updated_at) VALUES (?, ?, ?, ?, ?, ?, ?)")
            .bind(city)
            .bind(name)
            .bind(lot.center_lat)
            .bind(lot.center_lon)
            .bind(lot.radius_m)
            .bind(lot.price_per_minute)
            .bind(now)
            .step();
        break;
    }
    case PRICE_UPDATE:
        Statement(connection_.get(),
                  "UPDATE prices SET center_lat = COALESCE(?, center_lat), "
                  "center_lon = COALESCE(?, center_lon), "
                  "radius_m = COALESCE(?, radius_m), "
                  "price_per_minute = COALESCE(?, price_per_minute), updated_at = ? "
                  "WHERE city = ? AND lot_name = ?")
            .bind(when(update.given.position, lot.center_lat))
            .bind(when(update.given.position, lot.center_lon))
            .bind(when(update.given.radius, lot.radius_m))
            .bind(when(update.given.price, lot.price_per_minute))
            .bind(now)
            .bind(city)
            .bind(name)
            .step();
        break;
    case PRICE_REMOVE:
        Statement(connection_.get(), "DELETE FROM prices WHERE city = ? AND lot_name = ?")
            .bind(city)
            .bind(name)
            .step();
        break;
    }
    return "";
}

UpdateResult Database::apply(const PriceUpdate &update, int max_lots)
{
    Transaction transaction(connection_.get());
    if (Statement(connection_.get(), "SELECT 1 FROM price_updates WHERE seq = ?")
            .bind(update.seq)
            .step()) {
        return {UpdateStatus::AlreadyProcessed, ""};
    }
    const std::string reason = change_lot(update, max_lots);
    Statement(connection_.get(),
              "INSERT INTO price_updates (seq, operation, city, lot_name, status, "
              "reason, processed_at) VALUES (?, ?, ?, ?, ?, ?, ?)")
        .bind(update.seq)
        .bind(std::string(price_operation_name(update.operation)))
        .bind(std::string(update.lot.city))
        .bind(std::string(update.lot.name))
        .bind(std::string(reason.empty() ? "APPLIED" : "REJECTED"))
        .bind(reason)
        .bind(utc_text(parking_now_ms()))
        .step();
    transaction.commit();
    return {reason.empty() ? UpdateStatus::Applied : UpdateStatus::Rejected, reason};
}

void Database::mark_updates_published()
{
    execute(connection_.get(), "UPDATE price_updates SET published = 1 WHERE published = 0");
}

std::vector<ParkingLot> Database::lots() const
{
    enum { City, Name, Latitude, Longitude, Radius, Price };

    std::vector<ParkingLot> result;
    Statement query(connection_.get(),
                    "SELECT city, lot_name, center_lat, center_lon, radius_m, "
                    "price_per_minute FROM prices ORDER BY city, lot_name");
    while (query.step()) {
        ParkingLot lot{};
        copy_name(lot.city, query.text(City));
        copy_name(lot.name, query.text(Name));
        lot.center_lat = query.real(Latitude);
        lot.center_lon = query.real(Longitude);
        lot.radius_m = query.real(Radius);
        lot.price_per_minute = query.integer(Price);
        result.push_back(lot);
    }
    return result;
}

void Database::store(const std::vector<ParkingEvent> &events)
{
    Transaction transaction(connection_.get());
    for (const ParkingEvent &event : events) {
        store_event(event);
    }
    transaction.commit();
}

void Database::store_event(const ParkingEvent &event)
{
    const bool ended = event.type == EventType::End;
    const std::string customer = event.customer_id;
    const std::string started_at = utc_text(event.started_at_ms);
    // A start event never changes a row, so a repeated one cannot reopen a completed
    // session.
    Statement(connection_.get(),
              "INSERT INTO customer_data (session_id, customer_id, latitude, longitude, "
              "city, lot_name, price_per_minute, started_at, ended_at, duration_sec, "
              "fee, status) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
              "ON CONFLICT (session_id) DO UPDATE SET ended_at = excluded.ended_at, "
              "duration_sec = excluded.duration_sec, fee = excluded.fee, "
              "status = excluded.status WHERE excluded.status = 'COMPLETED' "
              "AND customer_data.status <> 'COMPLETED' "
              "AND customer_data.customer_id = excluded.customer_id "
              "AND customer_data.started_at = excluded.started_at")
        .bind(event.session_id)
        .bind(customer)
        .bind(event.latitude)
        .bind(event.longitude)
        .bind(std::string(event.city))
        .bind(std::string(event.lot_name))
        .bind(event.price_per_minute)
        .bind(started_at)
        .bind(when(ended, utc_text(event.ended_at_ms)))
        .bind(when(ended, event.duration_sec))
        .bind(when(ended, event.fee))
        .bind(std::string(ended ? "COMPLETED" : "ACTIVE"))
        .step();

    const bool stored =
        Statement(connection_.get(),
                  "SELECT 1 FROM customer_data WHERE session_id = ? AND customer_id = ? "
                  "AND started_at = ? AND (? = 0 OR (ended_at = ? AND duration_sec = ? "
                  "AND fee = ?))")
            .bind(event.session_id)
            .bind(customer)
            .bind(started_at)
            .bind(int64_t{ended})
            .bind(utc_text(event.ended_at_ms))
            .bind(event.duration_sec)
            .bind(event.fee)
            .step();
    if (!stored) {
        keep_conflicting_event(event);
    }
}

void Database::keep_conflicting_event(const ParkingEvent &event)
{
    const bool ended = event.type == EventType::End;
    Statement(connection_.get(),
              "INSERT INTO conflicting_events (session_id, event, customer_id, latitude, "
              "longitude, city, lot_name, price_per_minute, started_at, ended_at, "
              "duration_sec, fee, received_at) "
              "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) ON CONFLICT DO NOTHING")
        .bind(event.session_id)
        .bind(std::string(ended ? "END" : "START"))
        .bind(std::string(event.customer_id))
        .bind(event.latitude)
        .bind(event.longitude)
        .bind(std::string(event.city))
        .bind(std::string(event.lot_name))
        .bind(event.price_per_minute)
        .bind(utc_text(event.started_at_ms))
        .bind(when(ended, utc_text(event.ended_at_ms)))
        .bind(when(ended, event.duration_sec))
        .bind(when(ended, event.fee))
        .bind(utc_text(parking_now_ms()))
        .step();
    if (sqlite3_changes(connection_.get()) > 0) {
        parking_log(PARKING_LOG_ERROR,
                    "parking event conflicts with a stored session, kept in table "
                    "conflicting_events session=%lld client=%s",
                    static_cast<long long>(event.session_id), event.customer_id);
    }
}

int Database::interrupt_sessions_before(int64_t session_id)
{
    Statement(connection_.get(),
              "UPDATE customer_data SET status = 'INTERRUPTED' "
              "WHERE status = 'ACTIVE' AND session_id < ?")
        .bind(session_id)
        .step();
    return sqlite3_changes(connection_.get());
}

}  // namespace parking
