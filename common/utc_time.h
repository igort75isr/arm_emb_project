/**
 * @file utc_time.h
 * @brief Wall-clock time in milliseconds and its ISO 8601 text form.
 */
#ifndef PARKING_UTC_TIME_H
#define PARKING_UTC_TIME_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Buffer size for parking_format_utc(), with the terminating zero. */
#define UTC_TIME_SIZE 32

/** @return Milliseconds since 1970-01-01 UTC. */
int64_t parking_now_ms(void);

/**
 * @brief Formats a time as 2026-12-12T18:47:26.120Z.
 * @param time_ms Milliseconds since 1970-01-01 UTC.
 * @param text Result.
 */
void parking_format_utc(int64_t time_ms, char text[UTC_TIME_SIZE]);

#ifdef __cplusplus
}
#endif

#endif
