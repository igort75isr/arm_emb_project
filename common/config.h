/**
 * @file config.h
 * @brief The CONFIG file shared by all programs of the parking system.
 *
 * The file has one `key = value` pair per line. Empty lines and lines that start
 * with '#' are ignored. A missing key keeps its default value; an unknown key or
 * a bad value is an error. See config/parking.conf for the list of keys.
 */
#ifndef PARKING_CONFIG_H
#define PARKING_CONFIG_H

#include <limits.h>
#include <stdbool.h>

#include "logger.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CONFIG_NAME_SIZE 64
#define CONFIG_CURRENCY_SIZE 8
#define CONFIG_ERROR_SIZE 512

/** Settings of the parking system. */
typedef struct {
    int port;                            /**< TCP port of the server. */
    char shm_name[CONFIG_NAME_SIZE];     /**< POSIX shared memory name. */
    int shm_size_bytes;                  /**< Shared memory size. */
    int max_lots;                        /**< Largest number of parking lots. */
    char currency[CONFIG_CURRENCY_SIZE]; /**< Currency of every price. */
    int db_sync_interval_ms;   /**< How often the database reads shared memory. */
    int updater_timeout_ms;    /**< How long the updater waits for a result. */
    int shutdown_timeout_ms;   /**< How long the server waits for the database. */
    ParkingLogLevel log_level; /**< Least severe level that is recorded. */
    bool log_to_journal;       /**< Also send logs to syslog. */
    char data_dir[PATH_MAX];   /**< Folder of the database and price files. */
    char log_dir[PATH_MAX];    /**< Folder of the log files. */
    char db_file[PATH_MAX];     /**< data_dir/parking.db */
    char update_file[PATH_MAX]; /**< data_dir/price_updates.csv */
    char prices_file[PATH_MAX]; /**< data_dir/prices.csv */
    char pid_file[PATH_MAX];    /**< data_dir/parking-db.pid */
    char session_id_file[PATH_MAX]; /**< data_dir/next_session_id */
} ParkingConfig;

/**
 * @brief Loads a CONFIG file and creates its data and log folders.
 *
 * Relative folders are relative to the folder of the CONFIG file.
 *
 * @param path CONFIG file, or NULL for the default location.
 * @param config Result.
 * @param error Reason of a failure.
 * @return false when the file cannot be used.
 */
bool parking_config_load(const char *path, ParkingConfig *config,
                         char error[CONFIG_ERROR_SIZE]);

/**
 * @brief Converts text to a whole number.
 * @return false when the text is not a number from @p minimum to @p maximum.
 */
bool parking_parse_int(const char *text, int minimum, int maximum, int *value);

#ifdef __cplusplus
}
#endif

#endif
