/**
 * @file logger.c
 * @brief Implementation of the shared logger.
 */
#define _DEFAULT_SOURCE

#include "logger.h"

#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

#include "utc_time.h"

#define MAX_PROGRAM_NAME 64
#define MAX_MESSAGE 1024
#define MAX_LINE (MAX_MESSAGE + MAX_PROGRAM_NAME + UTC_TIME_SIZE + 16)
#define LOG_FILE_MODE 0640
#define NO_FILE (-1)

static const struct {
    const char *name;
    const char *label;
    int syslog_priority;
} LEVELS[] = {
    [PARKING_LOG_ERROR] = {"error", "ERROR", LOG_ERR},
    [PARKING_LOG_WARNING] = {"warning", "WARNING", LOG_WARNING},
    [PARKING_LOG_INFO] = {"info", "INFO", LOG_INFO},
};

#define LEVEL_COUNT (sizeof(LEVELS) / sizeof(LEVELS[0]))

static struct {
    char program[MAX_PROGRAM_NAME];
    ParkingLogLevel level;
    int file;
    bool use_journal;
    bool use_terminal;
} logger = {"parking", PARKING_LOG_INFO, NO_FILE, false, true};

bool parking_log_open(const char *program, ParkingLogLevel level,
                      const char *directory, bool use_journal)
{
    char path[PATH_MAX];
    int length = snprintf(path, sizeof(path), "%s/%s.log", directory, program);
    if (length < 0 || (size_t)length >= sizeof(path)) {
        return false;
    }
    int file = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, LOG_FILE_MODE);
    if (file == NO_FILE) {
        return false;
    }

    parking_log_close();
    (void)snprintf(logger.program, sizeof(logger.program), "%s", program);
    logger.level = level;
    logger.file = file;
    logger.use_journal = use_journal;
    logger.use_terminal = isatty(STDERR_FILENO) == 1;
    if (use_journal) {
        openlog(logger.program, LOG_PID, LOG_DAEMON);
    }
    return true;
}

static void replace_control_characters(char *text)
{
    for (; *text != '\0'; text++) {
        unsigned char character = (unsigned char)*text;
        if (character < ' ' || character == 0x7F) {
            *text = '?';
        }
    }
}

void parking_log(ParkingLogLevel level, const char *format, ...)
{
    if (level > logger.level) {
        return;
    }

    char message[MAX_MESSAGE];
    va_list arguments;
    va_start(arguments, format);
    (void)vsnprintf(message, sizeof(message), format, arguments);
    va_end(arguments);
    replace_control_characters(message);

    char timestamp[UTC_TIME_SIZE];
    parking_format_utc(parking_now_ms(), timestamp);
    char line[MAX_LINE];
    int length = snprintf(line, sizeof(line), "%s %-7s %s  %s\n", timestamp,
                          LEVELS[level].label, logger.program, message);
    if (length < 0) {
        return;
    }

    bool written = logger.file != NO_FILE &&
                   write(logger.file, line, (size_t)length) == length;
    if (logger.use_terminal || (logger.file != NO_FILE && !written)) {
        (void)fputs(line, stderr);
    }
    if (logger.use_journal) {
        syslog(LEVELS[level].syslog_priority, "%s", message);
    }
}

void parking_log_close(void)
{
    if (logger.file != NO_FILE) {
        (void)close(logger.file);
        logger.file = NO_FILE;
    }
    if (logger.use_journal) {
        closelog();
        logger.use_journal = false;
    }
    logger.use_terminal = true;
}

bool parking_log_parse_level(const char *name, ParkingLogLevel *level)
{
    for (size_t i = 0; i < LEVEL_COUNT; i++) {
        if (strcasecmp(name, LEVELS[i].name) == 0) {
            *level = (ParkingLogLevel)i;
            return true;
        }
    }
    return false;
}
