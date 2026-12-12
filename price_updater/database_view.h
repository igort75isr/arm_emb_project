/**
 * @file database_view.h
 * @brief Read-only access of the price updater to the database.
 */
#ifndef PARKING_DATABASE_VIEW_H
#define PARKING_DATABASE_VIEW_H

#include <stdbool.h>
#include <stdint.h>

#define REASON_SIZE 256

/** What the database did with an update. */
typedef enum { RESULT_WAITING, RESULT_APPLIED, RESULT_REJECTED } UpdateOutcome;

/**
 * @brief Finds the largest number of a processed update.
 * @param seq Result; 0 when the database does not exist yet.
 * @return false when the database cannot be read.
 */
bool view_last_update(const char *db_file, int64_t *seq);

/**
 * @brief Waits until the database has processed an update.
 * @param seq Number of the update.
 * @param timeout_ms Longest waiting time.
 * @param reason Why the update was rejected.
 * @return RESULT_WAITING when there was no result in time.
 */
UpdateOutcome view_wait_for_update(const char *db_file, int64_t seq, int timeout_ms,
                                   char reason[REASON_SIZE]);

/** Prints all parking lots. @return false when the database cannot be read. */
bool view_print_lots(const char *db_file);

/** Prints all customer records. @return false when the database cannot be read. */
bool view_print_customers(const char *db_file);

#endif
