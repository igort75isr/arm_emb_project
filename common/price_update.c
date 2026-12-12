/**
 * @file price_update.c
 * @brief Implementation of the price update file.
 */
#define _DEFAULT_SOURCE

#include "price_update.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <unistd.h>

#include "utc_time.h"

#define UPDATE_FILE_MODE 0640
#define DECIMAL 10
#define HEADER_FIELD_COUNT 3
#define FIELD_COUNT (HEADER_FIELD_COUNT + LOT_FIELD_COUNT)
#define MAX_UPDATE_LINE (LOT_TEXT_SIZE + 96)

static const char *const OPERATION_NAMES[] = {
    [PRICE_ADD] = "add",
    [PRICE_UPDATE] = "update",
    [PRICE_REMOVE] = "remove",
};

#define OPERATION_COUNT (sizeof(OPERATION_NAMES) / sizeof(OPERATION_NAMES[0]))

const char *price_operation_name(PriceOperation operation)
{
    return OPERATION_NAMES[operation];
}

bool price_operation_parse(const char *name, PriceOperation *operation)
{
    for (size_t i = 0; i < OPERATION_COUNT; i++) {
        if (strcmp(name, OPERATION_NAMES[i]) == 0) {
            *operation = (PriceOperation)i;
            return true;
        }
    }
    return false;
}

bool price_update_complete(const PriceUpdate *update)
{
    const LotFieldSet *given = &update->given;
    switch (update->operation) {
    case PRICE_ADD:
        return given->position && given->radius && given->price;
    case PRICE_UPDATE:
        return given->position || given->radius || given->price;
    case PRICE_REMOVE:
        return !given->position && !given->radius && !given->price;
    }
    return false;
}

static bool parse_seq(const char *text, int64_t *seq)
{
    char *end = NULL;
    errno = 0;
    *seq = strtoll(text, &end, DECIMAL);
    return errno == 0 && end != text && (*end == '\0' || *end == ',') && *seq > 0;
}

bool price_update_parse(const char *line, PriceUpdate *update)
{
    enum { SEQ, TIME, OPERATION };

    char copy[MAX_UPDATE_LINE];
    char *fields[FIELD_COUNT];
    int length = snprintf(copy, sizeof(copy), "%s", line);
    return length > 0 && (size_t)length < sizeof(copy) &&
           parking_split_fields(copy, fields, FIELD_COUNT) &&
           parse_seq(fields[SEQ], &update->seq) &&
           price_operation_parse(fields[OPERATION], &update->operation) &&
           parking_lot_parse(fields + HEADER_FIELD_COUNT, &update->lot,
                             &update->given) &&
           price_update_complete(update);
}

/**
 * Finds the largest number in the file and whether its last line is complete.
 * A line without a newline is left when an updater stops while writing.
 */
static bool scan_file(int fd, int64_t *last_seq, bool *ends_with_newline)
{
    int scan_fd = dup(fd);
    FILE *file = scan_fd == -1 ? NULL : fdopen(scan_fd, "r");
    if (file == NULL) {
        if (scan_fd != -1) {
            (void)close(scan_fd);
        }
        return false;
    }
    char *line = NULL;
    size_t size = 0;
    ssize_t length;
    while ((length = getline(&line, &size, file)) > 0) {
        int64_t seq;
        if (parse_seq(line, &seq) && seq > *last_seq) {
            *last_seq = seq;
        }
        *ends_with_newline = line[length - 1] == '\n';
    }
    bool complete = feof(file) != 0;
    free(line);
    (void)fclose(file);
    return complete;
}

static bool append_locked(int fd, int64_t last_seq, PriceUpdate *update)
{
    bool ends_with_newline = true;
    if (!scan_file(fd, &last_seq, &ends_with_newline)) {
        return false;
    }
    update->seq = last_seq + 1;

    char timestamp[UTC_TIME_SIZE];
    char lot[LOT_TEXT_SIZE];
    char line[MAX_UPDATE_LINE];
    parking_format_utc(parking_now_ms(), timestamp);
    parking_lot_format(&update->lot, update->given, lot);
    int length = snprintf(line, sizeof(line), "%s%" PRId64 ",%s,%s,%s\n",
                          ends_with_newline ? "" : "\n", update->seq, timestamp,
                          price_operation_name(update->operation), lot);
    return length > 0 && (size_t)length < sizeof(line) &&
           write(fd, line, (size_t)length) == length && fsync(fd) == 0;
}

bool price_update_append(const char *path, int64_t last_known_seq, PriceUpdate *update)
{
    int fd = open(path, O_RDWR | O_CREAT | O_APPEND | O_CLOEXEC, UPDATE_FILE_MODE);
    if (fd == -1) {
        return false;
    }
    bool appended = flock(fd, LOCK_EX) == 0 && append_locked(fd, last_known_seq, update);
    int error = errno;
    (void)close(fd);
    errno = error;
    return appended;
}
