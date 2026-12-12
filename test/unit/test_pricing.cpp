#include <cmath>
#include <limits>
#include <vector>

#include "check.hpp"
#include "pricing.hpp"

using parking::calculate_fee;
using parking::distance_m;
using parking::find_lot;

namespace {

ParkingLot lot(const char *name, double lat, double lon, double radius)
{
    ParkingLot result{};
    CHECK(parking_lot_set_name(result.city, "Tel Aviv"));
    CHECK(parking_lot_set_name(result.name, name));
    result.center_lat = lat;
    result.center_lon = lon;
    result.radius_m = radius;
    return result;
}

}  // namespace

TEST(fee_charges_every_started_minute)
{
    CHECK(calculate_fee(0, 25) == 25);
    CHECK(calculate_fee(1, 25) == 25);
    CHECK(calculate_fee(60, 25) == 25);
    CHECK(calculate_fee(61, 25) == 50);
    CHECK(calculate_fee(125, 25) == 75);
    CHECK(calculate_fee(125, 0) == 0);
}

TEST(fee_handles_large_values)
{
    constexpr int64_t kMax = std::numeric_limits<int64_t>::max();
    CHECK(calculate_fee(365LL * 24 * 3600, 100000) == 525600LL * 100000);
    CHECK(calculate_fee(kMax, 1) == kMax / 60 + 1);
    CHECK(calculate_fee(kMax, 100) == kMax);
}

TEST(distance_matches_known_values)
{
    CHECK(distance_m(32.0, 34.0, 32.0, 34.0) == 0.0);
    CHECK(std::fabs(distance_m(0.0, 0.0, 1.0, 0.0) - 111194.9) < 1.0);
    CHECK(distance_m(0.0, 179.9999, 0.0, -179.9999) < 30.0);
}

TEST(lot_is_matched_inside_and_on_the_edge_only)
{
    // 0.001 degrees of latitude is 111.19 m.
    const double edge = distance_m(32.0, 34.0, 32.001, 34.0);
    const std::vector<ParkingLot> lots = {lot("A", 32.0, 34.0, edge)};
    CHECK(find_lot(lots.data(), lots.size(), 32.0, 34.0) == &lots[0]);
    CHECK(find_lot(lots.data(), lots.size(), 32.001, 34.0) == &lots[0]);
    CHECK(find_lot(lots.data(), lots.size(), 32.0011, 34.0) == nullptr);
}

TEST(nearest_lot_wins_when_lots_overlap)
{
    const std::vector<ParkingLot> lots = {lot("A", 32.0, 34.0, 500),
                                          lot("B", 32.002, 34.0, 500)};
    CHECK(find_lot(lots.data(), lots.size(), 32.0005, 34.0) == &lots[0]);
    CHECK(find_lot(lots.data(), lots.size(), 32.0015, 34.0) == &lots[1]);
}

TEST(empty_table_has_no_lot)
{
    CHECK(find_lot(nullptr, 0, 32.0, 34.0) == nullptr);
}
