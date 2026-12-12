/**
 * @file price_file.hpp
 * @brief The price file: the current parking lots and prices as text.
 *
 * The database writes the file after every change. The server reads it at startup,
 * so it can calculate fees before the database process runs. Each line is
 * `city,lot,lat,lon,radius,price`.
 */
#ifndef PARKING_PRICE_FILE_HPP
#define PARKING_PRICE_FILE_HPP

#include <string>
#include <vector>

#include "parking_lot.h"

namespace parking {

/**
 * @brief Reads all lots. Lines that are not valid are logged and skipped.
 * @return The lots; empty when the file does not exist.
 */
std::vector<ParkingLot> load_price_file(const std::string &path);

/**
 * @brief Replaces the file. Readers see the old or the new file, never a part.
 * @throws std::system_error when the file cannot be written.
 */
void save_price_file(const std::string &path, const std::vector<ParkingLot> &lots);

}  // namespace parking

#endif
