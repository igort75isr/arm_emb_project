/**
 * @file pricing.hpp
 * @brief Finds the parking lot of a vehicle and calculates its fee.
 */
#ifndef PARKING_PRICING_HPP
#define PARKING_PRICING_HPP

#include <cstddef>
#include <cstdint>

#include "parking_lot.h"

namespace parking {

/** @return Distance in meters between two positions given in degrees. */
double distance_m(double lat1, double lon1, double lat2, double lon2);

/**
 * @brief Finds the lot that contains a position.
 *
 * A lot contains every position within its radius, the edge included. When lots
 * overlap, the one with the nearest center is chosen.
 *
 * @return The lot, or nullptr when no lot contains the position.
 */
const ParkingLot *find_lot(const ParkingLot *lots, size_t count, double latitude,
                           double longitude);

/**
 * @brief Calculates a parking fee.
 *
 * Every started minute is charged in full, and at least one minute is charged.
 *
 * @param duration_seconds Parking time, 0 or more.
 * @param price_per_minute Price in the smallest currency unit.
 * @return The fee in the same unit, limited to the largest int64_t.
 */
int64_t calculate_fee(int64_t duration_seconds, int64_t price_per_minute);

}  // namespace parking

#endif
