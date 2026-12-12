/**
 * @file utc_time.c
 * @brief Implementation of the UTC time helpers.
 */
#define _POSIX_C_SOURCE 200809L

#include "utc_time.h"

#include <stdio.h>
#include <time.h>

#define MS_PER_SECOND 1000
#define NS_PER_MS 1000000

int64_t parking_now_ms(void)
{
    struct timespec now;
    (void)clock_gettime(CLOCK_REALTIME, &now);
    return (int64_t)now.tv_sec * MS_PER_SECOND + now.tv_nsec / NS_PER_MS;
}

void parking_format_utc(int64_t time_ms, char text[UTC_TIME_SIZE])
{
    time_t seconds = (time_t)(time_ms / MS_PER_SECOND);
    struct tm utc;
    char date[UTC_TIME_SIZE - sizeof(".000Z") + 1] = "";
    if (gmtime_r(&seconds, &utc) != NULL) {
        (void)strftime(date, sizeof(date), "%Y-%m-%dT%H:%M:%S", &utc);
    }
    (void)snprintf(text, UTC_TIME_SIZE, "%s.%03uZ", date,
                   (unsigned int)(time_ms % MS_PER_SECOND) % MS_PER_SECOND);
}
