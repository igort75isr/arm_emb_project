/**
 * @file parking_lot.c
 * @brief Implementation of the parking lot text form.
 */
#include "parking_lot.h"

#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LATITUDE 90.0
#define MAX_LONGITUDE 180.0
#define MAX_RADIUS_M 100000.0
#define PRICE_UNITS 100
#define PRICE_DECIMALS 2
#define MAX_PRICE_DIGITS 7
#define DECIMAL 10
#define DELETE_CHARACTER 0x7F
#define NUMBER_TEXT_SIZE 32
#define DIGITS "0123456789"

bool parking_lot_set_name(char target[LOT_NAME_SIZE], const char *text)
{
    size_t length = strlen(text);
    if (length == 0 || length >= LOT_NAME_SIZE) {
        return false;
    }
    for (const char *cursor = text; *cursor != '\0'; cursor++) {
        unsigned char character = (unsigned char)*cursor;
        if (character < ' ' || character == DELETE_CHARACTER || character == ',' ||
            character == '"') {
            return false;
        }
    }
    memcpy(target, text, length + 1);
    return true;
}

static bool parse_number(const char *text, double *value)
{
    char *end = NULL;
    errno = 0;
    *value = strtod(text, &end);
    return errno == 0 && end != text && *end == '\0' && isfinite(*value);
}

bool parking_parse_latitude(const char *text, double *value)
{
    return parse_number(text, value) && fabs(*value) <= MAX_LATITUDE;
}

bool parking_parse_longitude(const char *text, double *value)
{
    return parse_number(text, value) && fabs(*value) <= MAX_LONGITUDE;
}

bool parking_parse_radius(const char *text, double *value)
{
    return parse_number(text, value) && *value > 0.0 && *value <= MAX_RADIUS_M;
}

bool parking_parse_price(const char *text, int64_t *price)
{
    size_t whole_digits = strspn(text, DIGITS);
    if (whole_digits == 0 || whole_digits > MAX_PRICE_DIGITS) {
        return false;
    }
    int64_t result = strtoll(text, NULL, DECIMAL) * PRICE_UNITS;

    const char *decimals = text + whole_digits;
    if (*decimals == '.') {
        decimals++;
        size_t decimal_digits = strspn(decimals, DIGITS);
        if (decimal_digits == 0 || decimal_digits > PRICE_DECIMALS) {
            return false;
        }
        int64_t unit = PRICE_UNITS / DECIMAL;
        for (; decimal_digits > 0; decimal_digits--, decimals++) {
            result += (*decimals - '0') * unit;
            unit /= DECIMAL;
        }
    }
    if (*decimals != '\0') {
        return false;
    }
    *price = result;
    return true;
}

void parking_format_price(int64_t price, char text[PRICE_TEXT_SIZE])
{
    (void)snprintf(text, PRICE_TEXT_SIZE, "%" PRId64 ".%0*d", price / PRICE_UNITS,
                   PRICE_DECIMALS, (int)(price % PRICE_UNITS));
}

bool parking_split_fields(char *line, char *fields[], int count)
{
    for (int i = 0; i < count; i++) {
        if (line == NULL) {
            return false;
        }
        fields[i] = line;
        line = strchr(line, ',');
        if (line != NULL) {
            *line++ = '\0';
        }
    }
    return line == NULL;
}

bool parking_lot_parse(char *const fields[LOT_FIELD_COUNT], ParkingLot *lot,
                       LotFieldSet *given)
{
    enum { CITY, NAME, LATITUDE, LONGITUDE, RADIUS, PRICE };

    memset(lot, 0, sizeof(*lot));
    given->position = *fields[LATITUDE] != '\0' || *fields[LONGITUDE] != '\0';
    given->radius = *fields[RADIUS] != '\0';
    given->price = *fields[PRICE] != '\0';
    return parking_lot_set_name(lot->city, fields[CITY]) &&
           parking_lot_set_name(lot->name, fields[NAME]) &&
           (!given->position ||
            (parking_parse_latitude(fields[LATITUDE], &lot->center_lat) &&
             parking_parse_longitude(fields[LONGITUDE], &lot->center_lon))) &&
           (!given->radius || parking_parse_radius(fields[RADIUS], &lot->radius_m)) &&
           (!given->price ||
            parking_parse_price(fields[PRICE], &lot->price_per_minute));
}

void parking_lot_format(const ParkingLot *lot, LotFieldSet given,
                        char text[LOT_TEXT_SIZE])
{
    char position[2 * NUMBER_TEXT_SIZE] = ",";
    char radius[NUMBER_TEXT_SIZE] = "";
    char price[PRICE_TEXT_SIZE] = "";
    if (given.position) {
        (void)snprintf(position, sizeof(position), "%.7f,%.7f", lot->center_lat,
                       lot->center_lon);
    }
    if (given.radius) {
        (void)snprintf(radius, sizeof(radius), "%.2f", lot->radius_m);
    }
    if (given.price) {
        parking_format_price(lot->price_per_minute, price);
    }
    (void)snprintf(text, LOT_TEXT_SIZE, "%s,%s,%s,%s,%s", lot->city, lot->name, position,
                   radius, price);
}
