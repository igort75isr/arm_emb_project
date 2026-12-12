/**
 * @file logger.h
 * @brief Logging shared by all programs of the parking system.
 *
 * Every message is written to the program's own log file and, when enabled, to
 * syslog. On a systemd computer syslog messages are stored by the journal. When
 * the program runs in a terminal the message is also printed to stderr.
 *
 * The programs are single-threaded, so the logger keeps its state without locks.
 * Each line is written with one append, so programs may share a log folder.
 */
#ifndef PARKING_LOGGER_H
#define PARKING_LOGGER_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Message levels, from most to least severe. */
typedef enum {
    PARKING_LOG_ERROR,   /**< An operation failed. */
    PARKING_LOG_WARNING, /**< The program continues, but something is wrong. */
    PARKING_LOG_INFO     /**< Normal event. */
} ParkingLogLevel;

/**
 * @brief Opens the log. Messages before this call go only to stderr.
 * @param program Program name; also the log file name, without ".log".
 * @param level Least severe level that is recorded.
 * @param directory Existing folder for the log file.
 * @param use_journal Also send messages to syslog.
 * @return false when the log file cannot be opened; errno tells why.
 */
bool parking_log_open(const char *program, ParkingLogLevel level,
                      const char *directory, bool use_journal);

/**
 * @brief Records one message. Control characters are replaced by '?'.
 * @param level Message level.
 * @param format printf format, followed by its arguments.
 */
void parking_log(ParkingLogLevel level, const char *format, ...)
    __attribute__((format(printf, 2, 3)));

/** Closes the log file and syslog. */
void parking_log_close(void);

/**
 * @brief Converts "error", "warning" or "info" to a level.
 * @return false when @p name is none of them.
 */
bool parking_log_parse_level(const char *name, ParkingLogLevel *level);

#ifdef __cplusplus
}
#endif

#endif
