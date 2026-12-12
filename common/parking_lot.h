/**
 * @file parking_lot.h
 * @brief A parking lot with its location and price, and its text form.
 *
 * Prices are whole numbers of the currency's smallest unit (agorot for ILS), so
 * fees have no rounding errors. In files and on the command line they are written
 * as decimals, such as 0.25.
 */
#ifndef PARKING_LOT_H
#define PARKING_LOT_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Size of a city or lot name, with the terminating zero. */
#define LOT_NAME_SIZE 64
/** Buffer size for parking_format_price(). */
#define PRICE_TEXT_SIZE 32
/** Number of fields in the text form: city,lot,lat,lon,radius,price. */
#define LOT_FIELD_COUNT 6
/** Buffer size for the text form. */
#define LOT_TEXT_SIZE 320

/** One parking lot. City and name together identify it. */
typedef struct {
    char city[LOT_NAME_SIZE];
    char name[LOT_NAME_SIZE];
    double center_lat;        /**< Degrees, -90 to 90. */
    double center_lon;        /**< Degrees, -180 to 180. */
    double radius_m;          /**< Meters, above 0. */
    int64_t price_per_minute; /**< Smallest currency unit. */
} ParkingLot;

/** Tells which values of a ParkingLot were given. */
typedef struct {
    bool position;
    bool radius;
    bool price;
} LotFieldSet;

/**
 * @brief Sets a city or lot name.
 * @return false when it is empty, too long, or has a comma, a quote or a control
 *         character.
 */
bool parking_lot_set_name(char target[LOT_NAME_SIZE], const char *text);

/** Reads a latitude. @return false when it is not from -90 to 90. */
bool parking_parse_latitude(const char *text, double *value);
/** Reads a longitude. @return false when it is not from -180 to 180. */
bool parking_parse_longitude(const char *text, double *value);
/** Reads a radius in meters. @return false when it is not above 0 or too large. */
bool parking_parse_radius(const char *text, double *value);
/** Reads a price such as 0.25. @return false unless it is >= 0 with <= 2 decimals. */
bool parking_parse_price(const char *text, int64_t *price);
/** Writes a price as a decimal with two digits after the point. */
void parking_format_price(int64_t price, char text[PRICE_TEXT_SIZE]);

/**
 * @brief Splits a line at its commas, in place.
 * @return false when the line does not have exactly @p count fields.
 */
bool parking_split_fields(char *line, char *fields[], int count);

/**
 * @brief Reads the fields city,lot,lat,lon,radius,price.
 *
 * Every field after the lot name may be empty. Latitude and longitude must be
 * given together.
 *
 * @param fields The LOT_FIELD_COUNT fields.
 * @param lot Result; values that are not given are 0.
 * @param given Tells which values were given.
 * @return false when a field is not valid.
 */
bool parking_lot_parse(char *const fields[LOT_FIELD_COUNT], ParkingLot *lot,
                       LotFieldSet *given);

/** Writes the text form. Values that are not in @p given stay empty. */
void parking_lot_format(const ParkingLot *lot, LotFieldSet given,
                        char text[LOT_TEXT_SIZE]);

#ifdef __cplusplus
}
#endif

#endif
