#include <cstring>

#include "check.hpp"
#include "database.hpp"

using parking::Database;
using parking::EventType;
using parking::ParkingEvent;
using parking::Statement;
using parking::UpdateStatus;
using parking_test::TemporaryDirectory;

namespace {

constexpr int kMaxLots = 3;

/** Applies "operation,city,lot,lat,lon,radius,price" with the next number. */
class Updates {
public:
    explicit Updates(Database &database) : database_(database) {}

    parking::UpdateResult apply(const std::string &line)
    {
        return repeat(++seq_, line);
    }

    parking::UpdateResult repeat(int seq, const std::string &line)
    {
        PriceUpdate update;
        CHECK(price_update_parse((std::to_string(seq) + ",t," + line).c_str(), &update));
        return database_.apply(update, kMaxLots);
    }

private:
    Database &database_;
    int seq_ = 0;
};

ParkingEvent event(EventType type, int64_t session_id)
{
    ParkingEvent result{};
    result.type = type;
    result.session_id = session_id;
    std::strcpy(result.customer_id, "10.0.0.1");
    result.latitude = 32.5;
    result.longitude = 34.5;
    std::strcpy(result.city, "Haifa");
    std::strcpy(result.lot_name, "Port");
    result.price_per_minute = 25;
    result.started_at_ms = 1000000000000;
    if (type == EventType::End) {
        result.ended_at_ms = 1000000125000;
        result.duration_sec = 125;
        result.fee = 75;
    }
    return result;
}

/** Reads the database through its own connection. */
std::string query(const std::string &path, const char *sql)
{
    sqlite3 *connection = nullptr;
    CHECK(sqlite3_open(path.c_str(), &connection) == SQLITE_OK);
    std::string result;
    {
        Statement statement(connection, sql);
        while (statement.step()) {
            result += statement.text(0) + ";";
        }
    }
    sqlite3_close(connection);
    return result;
}

constexpr const char *kCustomerRow =
    "SELECT session_id || '|' || customer_id || '|' || latitude || '|' || longitude || '|' "
    "|| city || '|' || lot_name || '|' || price_per_minute || '|' || started_at || '|' || "
    "IFNULL(ended_at, '') || '|' || IFNULL(duration_sec, '') || '|' || IFNULL(fee, '') || "
    "'|' || status FROM customer_data ORDER BY session_id";

}  // namespace

TEST(database_adds_updates_and_removes_lots)
{
    TemporaryDirectory directory;
    Database database(directory.file("parking.db"));
    Updates updates(database);
    CHECK(updates.apply("add,Haifa,Port,32.8,35,150,0.25").status == UpdateStatus::Applied);
    CHECK(updates.apply("add,Haifa,Beach,32.9,34.9,80,0.10").status == UpdateStatus::Applied);
    CHECK(database.lots().size() == 2);

    CHECK(updates.apply("update,Haifa,Port,,,,0.30").status == UpdateStatus::Applied);
    ParkingLot port = database.lots()[1];
    CHECK(std::string(port.name) == "Port" && port.price_per_minute == 30);
    CHECK(port.center_lat == 32.8 && port.center_lon == 35 && port.radius_m == 150);

    CHECK(updates.apply("update,Haifa,Port,32.81,35.01,,").status == UpdateStatus::Applied);
    port = database.lots()[1];
    CHECK(port.center_lat == 32.81 && port.center_lon == 35.01);
    CHECK(port.price_per_minute == 30 && port.radius_m == 150);
    CHECK(database.lots()[0].center_lat == 32.9);

    CHECK(updates.apply("update,Haifa,Port,,,99,").status == UpdateStatus::Applied);
    CHECK(database.lots()[1].radius_m == 99);

    CHECK(updates.apply("remove,Haifa,Port,,,,").status == UpdateStatus::Applied);
    CHECK(database.lots().size() == 1);
}

TEST(database_rejects_impossible_updates)
{
    TemporaryDirectory directory;
    Database database(directory.file("parking.db"));
    Updates updates(database);
    updates.apply("add,Haifa,Port,32.8,35,150,0.25");
    for (const char *line : {"add,Haifa,Port,1,2,3,9", "update,Haifa,Nowhere,,,,9",
                             "remove,Haifa,Nowhere,,,,"}) {
        const auto result = updates.apply(line);
        CHECK(result.status == UpdateStatus::Rejected && !result.reason.empty());
    }
    CHECK(database.lots().size() == 1 && database.lots()[0].price_per_minute == 25);

    updates.apply("add,Haifa,Second,1,2,3,1");
    updates.apply("add,Haifa,Third,1,2,3,1");
    CHECK(updates.apply("add,Haifa,Fourth,1,2,3,1").status == UpdateStatus::Rejected);
    CHECK(database.lots().size() == kMaxLots);
}

TEST(database_applies_each_update_once)
{
    TemporaryDirectory directory;
    const std::string path = directory.file("parking.db");
    {
        Database database(path);
        Updates updates(database);
        updates.apply("add,Haifa,Port,32.8,35,150,0.25");
        updates.apply("update,Haifa,Port,,,,0.30");
    }
    Database reopened(path);
    Updates updates(reopened);
    CHECK(updates.repeat(1, "add,Haifa,Port,32.8,35,150,0.25").status ==
          UpdateStatus::AlreadyProcessed);
    CHECK(updates.repeat(2, "update,Haifa,Port,,,,0.99").status ==
          UpdateStatus::AlreadyProcessed);
    CHECK(reopened.lots()[0].price_per_minute == 30);
}

TEST(database_stores_one_row_per_session)
{
    TemporaryDirectory directory;
    const std::string path = directory.file("parking.db");
    Database database(path);
    database.store({event(EventType::Start, 7)});
    CHECK(query(path, kCustomerRow) ==
          "7|10.0.0.1|32.5|34.5|Haifa|Port|25|2001-09-09T01:46:40.000Z||||ACTIVE;");

    const std::string completed =
        "7|10.0.0.1|32.5|34.5|Haifa|Port|25|2001-09-09T01:46:40.000Z|"
        "2001-09-09T01:48:45.000Z|125|75|COMPLETED;";
    database.store({event(EventType::End, 7)});
    CHECK(query(path, kCustomerRow) == completed);
    database.store({event(EventType::Start, 7), event(EventType::End, 7)});
    CHECK(query(path, kCustomerRow) == completed);
}

TEST(database_keeps_conflicting_events)
{
    TemporaryDirectory directory;
    const std::string path = directory.file("parking.db");
    Database database(path);
    database.store({event(EventType::Start, 7)});
    const std::string active = query(path, kCustomerRow);

    ParkingEvent other = event(EventType::End, 7);
    std::strcpy(other.customer_id, "10.0.0.2");
    database.store({other});
    other = event(EventType::End, 7);
    other.started_at_ms += 1000;
    database.store({other});
    CHECK(query(path, kCustomerRow) == active);

    database.store({event(EventType::End, 7)});
    const std::string completed = query(path, kCustomerRow);
    other = event(EventType::End, 7);
    other.fee = 999;
    database.store({other});
    CHECK(query(path, kCustomerRow) == completed);
    // The same events again, as after a crash between the commit and the queue change.
    database.store({other, event(EventType::Start, 7), event(EventType::End, 7)});
    CHECK(query(path, kCustomerRow) == completed);

    other = event(EventType::Start, 7);
    std::strcpy(other.customer_id, "10.0.0.3");
    database.store({other});
    database.store({other});
    CHECK(query(path, "SELECT event || ' ' || customer_id || ' ' || started_at || ' ' || "
                      "IFNULL(ended_at, '-') || ' ' || IFNULL(fee, '-') "
                      "FROM conflicting_events ORDER BY rowid") ==
          "END 10.0.0.2 2001-09-09T01:46:40.000Z 2001-09-09T01:48:45.000Z 75;"
          "END 10.0.0.1 2001-09-09T01:46:41.000Z 2001-09-09T01:48:45.000Z 75;"
          "END 10.0.0.1 2001-09-09T01:46:40.000Z 2001-09-09T01:48:45.000Z 999;"
          "START 10.0.0.3 2001-09-09T01:46:40.000Z - -;");
}

TEST(database_interrupts_only_old_active_sessions)
{
    TemporaryDirectory directory;
    const std::string path = directory.file("parking.db");
    Database database(path);
    database.store({event(EventType::Start, 1), event(EventType::Start, 2),
                    event(EventType::End, 2), event(EventType::Start, 5)});
    CHECK(database.interrupt_sessions_before(5) == 1);
    CHECK(query(path, "SELECT status FROM customer_data ORDER BY session_id") ==
          "INTERRUPTED;COMPLETED;ACTIVE;");
}

TEST(database_that_cannot_be_opened_is_an_error)
{
    bool failed = false;
    try {
        Database database("/nonexistent/parking.db");
    } catch (const parking::DatabaseError &) {
        failed = true;
    }
    CHECK(failed);
}
