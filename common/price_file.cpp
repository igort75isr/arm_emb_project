/**
 * @file price_file.cpp
 * @brief Implementation of the price file.
 */
#include "price_file.hpp"

#include <array>
#include <cstdio>
#include <fstream>

#include "logger.h"
#include "system_failure.hpp"

namespace parking {
namespace {

constexpr LotFieldSet kAllFields = {true, true, true};

bool parse_lot(std::string line, ParkingLot &lot)
{
    std::array<char *, LOT_FIELD_COUNT> fields{};
    LotFieldSet given{};
    return parking_split_fields(line.data(), fields.data(), LOT_FIELD_COUNT) &&
           parking_lot_parse(fields.data(), &lot, &given) && given.position &&
           given.radius && given.price;
}

}  // namespace

std::vector<ParkingLot> load_price_file(const std::string &path)
{
    std::vector<ParkingLot> lots;
    std::ifstream file(path);
    std::string line;
    while (std::getline(file, line)) {
        ParkingLot lot;
        if (parse_lot(line, lot)) {
            lots.push_back(lot);
        } else {
            parking_log(PARKING_LOG_WARNING, "price file line skipped: %s", line.c_str());
        }
    }
    return lots;
}

void save_price_file(const std::string &path, const std::vector<ParkingLot> &lots)
{
    const std::string temporary = path + ".tmp";
    std::ofstream file(temporary, std::ios::trunc);
    for (const ParkingLot &lot : lots) {
        std::array<char, LOT_TEXT_SIZE> text{};
        parking_lot_format(&lot, kAllFields, text.data());
        file << text.data() << '\n';
    }
    file.close();
    if (!file || std::rename(temporary.c_str(), path.c_str()) == -1) {
        throw_errno("write " + path);
    }
}

}  // namespace parking
