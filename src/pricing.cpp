/**
 * @file pricing.cpp
 * @brief Implementation of lot matching and fee calculation.
 */
#include "pricing.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace parking {
namespace {

constexpr double kEarthRadiusM = 6371000.0;
constexpr double kPi = 3.14159265358979323846;
constexpr double kHalfCircleDegrees = 180.0;
constexpr int64_t kSecondsPerMinute = 60;

double radians(double degrees)
{
    return degrees * kPi / kHalfCircleDegrees;
}

double squared_sine_of_half(double angle)
{
    const double sine = std::sin(angle / 2.0);
    return sine * sine;
}

}  // namespace

double distance_m(double lat1, double lon1, double lat2, double lon2)
{
    // Haversine formula: accurate for short distances and across longitude 180.
    const double h = squared_sine_of_half(radians(lat2 - lat1)) +
                     std::cos(radians(lat1)) * std::cos(radians(lat2)) *
                         squared_sine_of_half(radians(lon2 - lon1));
    return 2.0 * kEarthRadiusM * std::asin(std::min(1.0, std::sqrt(h)));
}

const ParkingLot *find_lot(const ParkingLot *lots, size_t count, double latitude,
                           double longitude)
{
    const ParkingLot *nearest = nullptr;
    double nearest_distance = std::numeric_limits<double>::infinity();
    for (const ParkingLot *lot = lots; lot != lots + count; lot++) {
        const double distance =
            distance_m(latitude, longitude, lot->center_lat, lot->center_lon);
        if (distance <= lot->radius_m && distance < nearest_distance) {
            nearest = lot;
            nearest_distance = distance;
        }
    }
    return nearest;
}

int64_t calculate_fee(int64_t duration_seconds, int64_t price_per_minute)
{
    const int64_t started_minutes = duration_seconds / kSecondsPerMinute +
                                    (duration_seconds % kSecondsPerMinute > 0 ? 1 : 0);
    int64_t fee;
    if (__builtin_mul_overflow(std::max<int64_t>(started_minutes, 1), price_per_minute,
                               &fee)) {
        return std::numeric_limits<int64_t>::max();
    }
    return fee;
}

}  // namespace parking
