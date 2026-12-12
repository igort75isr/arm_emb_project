/**
 * @file price_update.h
 * @brief The price update file: an append-only list of price changes.
 *
 * The price updater appends one line per change and the database applies the
 * lines in order. The file is the audit trail and is never rewritten.
 *
 * Line format (empty fields mean "not changed"):
 *
 *     seq,time,operation,city,lot,lat,lon,radius,price
 *     7,2026-12-12T18:47:26.120Z,update,Tel Aviv,Dizengoff,,,,0.30
 */
#ifndef PARKING_PRICE_UPDATE_H
#define PARKING_PRICE_UPDATE_H

#include <stdbool.h>
#include <stdint.h>

#include "parking_lot.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { PRICE_ADD, PRICE_UPDATE, PRICE_REMOVE } PriceOperation;

/** One change of the price table. */
typedef struct {
    int64_t seq; /**< Number of the change, from 1. */
    PriceOperation operation;
    ParkingLot lot;    /**< City, name and the new values. */
    LotFieldSet given; /**< Which values change. */
} PriceUpdate;

/** @return "add", "update" or "remove". */
const char *price_operation_name(PriceOperation operation);

/** @return false when @p name is not an operation. */
bool price_operation_parse(const char *name, PriceOperation *operation);

/**
 * @brief Checks that a change has the values its operation needs.
 *
 * An add needs every value, an update at least one, and a remove none.
 */
bool price_update_complete(const PriceUpdate *update);

/**
 * @brief Reads one line of the file, without its newline.
 * @return false when the line is not valid.
 */
bool price_update_parse(const char *line, PriceUpdate *update);

/**
 * @brief Appends a change to the file and gives it the next number.
 *
 * The file is locked during the call, so several updaters may run together. The
 * data is on disk when the call returns.
 *
 * @param path Update file; created when missing.
 * @param last_known_seq Largest number already used elsewhere (0 when none).
 * @param update The change; its seq is set.
 * @return false on a file error; errno tells why.
 */
bool price_update_append(const char *path, int64_t last_known_seq, PriceUpdate *update);

#ifdef __cplusplus
}
#endif

#endif
