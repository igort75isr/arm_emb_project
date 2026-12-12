/**
 * @file database_view.c
 * @brief Implementation of the read-only database access.
 */
#define _DEFAULT_SOURCE

#include "database_view.h"

#include <sqlite3.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "logger.h"
#include "utc_time.h"

#define BUSY_TIMEOUT_MS 2000
#define POLL_INTERVAL_NS 10000000L
#define WHOLE_TEXT (-1)

static sqlite3 *open_database(const char *db_file)
{
    sqlite3 *database = NULL;
    if (sqlite3_open_v2(db_file, &database, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
        parking_log(PARKING_LOG_ERROR, "cannot open database %s: %s", db_file,
                    sqlite3_errmsg(database));
        (void)sqlite3_close(database);
        return NULL;
    }
    (void)sqlite3_busy_timeout(database, BUSY_TIMEOUT_MS);
    return database;
}

bool view_last_update(const char *db_file, int64_t *seq)
{
    *seq = 0;
    if (access(db_file, F_OK) == -1) {
        return true;
    }
    sqlite3 *database = open_database(db_file);
    if (database == NULL) {
        return false;
    }
    sqlite3_stmt *statement = NULL;
    bool found = sqlite3_prepare_v2(database, "SELECT MAX(seq) FROM price_updates",
                                    WHOLE_TEXT, &statement, NULL) == SQLITE_OK &&
                 sqlite3_step(statement) == SQLITE_ROW;
    if (found) {
        *seq = sqlite3_column_int64(statement, 0);
    } else {
        parking_log(PARKING_LOG_ERROR, "cannot read database %s: %s", db_file,
                    sqlite3_errmsg(database));
    }
    (void)sqlite3_finalize(statement);
    (void)sqlite3_close(database);
    return found;
}

/** Runs the prepared query once. The update is ready when its row is published. */
static UpdateOutcome read_outcome(sqlite3_stmt *statement, char reason[REASON_SIZE])
{
    UpdateOutcome outcome = RESULT_WAITING;
    if (sqlite3_step(statement) == SQLITE_ROW) {
        bool applied = sqlite3_column_int(statement, 0) != 0;
        outcome = applied ? RESULT_APPLIED : RESULT_REJECTED;
        (void)snprintf(reason, REASON_SIZE, "%s",
                       (const char *)sqlite3_column_text(statement, 1));
    }
    (void)sqlite3_reset(statement);
    return outcome;
}

UpdateOutcome view_wait_for_update(const char *db_file, int64_t seq, int timeout_ms,
                                   char reason[REASON_SIZE])
{
    static const char SQL[] = "SELECT status = 'APPLIED', reason FROM price_updates "
                              "WHERE seq = ? AND published = 1";
    const struct timespec poll_interval = {0, POLL_INTERVAL_NS};
    int64_t deadline = parking_now_ms() + timeout_ms;
    UpdateOutcome outcome = RESULT_WAITING;

    sqlite3 *database = open_database(db_file);
    if (database == NULL) {
        return outcome;
    }
    sqlite3_stmt *statement = NULL;
    if (sqlite3_prepare_v2(database, SQL, WHOLE_TEXT, &statement, NULL) == SQLITE_OK &&
        sqlite3_bind_int64(statement, 1, seq) == SQLITE_OK) {
        outcome = read_outcome(statement, reason);
        while (outcome == RESULT_WAITING && parking_now_ms() < deadline) {
            (void)nanosleep(&poll_interval, NULL);
            outcome = read_outcome(statement, reason);
        }
    }
    (void)sqlite3_finalize(statement);
    (void)sqlite3_close(database);
    return outcome;
}

/** Prints one row with tabs between the values. Used for rows and for the header. */
static int print_row(void *header_printed, int count, char **values, char **names)
{
    if (!*(bool *)header_printed) {
        *(bool *)header_printed = true;
        (void)print_row(header_printed, count, names, names);
    }
    for (int i = 0; i < count; i++) {
        (void)printf("%s%s", values[i] == NULL ? "-" : values[i],
                     i + 1 < count ? "\t" : "\n");
    }
    return 0;
}

static bool print_query(const char *db_file, const char *sql, const char *empty_message)
{
    sqlite3 *database = open_database(db_file);
    if (database == NULL) {
        return false;
    }
    bool header_printed = false;
    bool done =
        sqlite3_exec(database, sql, print_row, &header_printed, NULL) == SQLITE_OK;
    if (!done) {
        parking_log(PARKING_LOG_ERROR, "cannot read database %s: %s", db_file,
                    sqlite3_errmsg(database));
    } else if (!header_printed) {
        (void)puts(empty_message);
    }
    (void)sqlite3_close(database);
    return done;
}

bool view_print_lots(const char *db_file)
{
    return print_query(db_file,
                       "SELECT city, lot_name AS lot, center_lat AS lat, "
                       "center_lon AS lon, radius_m AS radius, "
                       "printf('%d.%02d', price_per_minute / 100, "
                       "price_per_minute % 100) AS price_per_minute, updated_at "
                       "FROM prices ORDER BY city, lot_name",
                       "No parking lots.");
}

bool view_print_customers(const char *db_file)
{
    return print_query(db_file,
                       "SELECT session_id, customer_id AS customer, latitude AS lat, "
                       "longitude AS lon, city, lot_name AS lot, "
                       "printf('%d.%02d', price_per_minute / 100, "
                       "price_per_minute % 100) AS price_per_minute, started_at, "
                       "ended_at, duration_sec, "
                       "CASE WHEN fee IS NOT NULL THEN "
                       "printf('%d.%02d', fee / 100, fee % 100) END AS fee, status "
                       "FROM customer_data ORDER BY session_id",
                       "No customer records.");
}
