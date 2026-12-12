/**
 * @file parking_event.hpp
 * @brief A parking start or end, sent from the server to the database.
 */
#ifndef PARKING_PARKING_EVENT_HPP
#define PARKING_PARKING_EVENT_HPP

#include <cstdint>

#include "parking_lot.h"

namespace parking {

/** Size of a customer identifier, with the terminating zero. */
constexpr int kCustomerIdSize = 64;

enum class EventType : int32_t { Start, End };

/**
 * One event. It has only plain data because it is stored in shared memory. An end
 * event repeats the values of the start event, so each event is complete.
 */
struct ParkingEvent {
    EventType type;
    int64_t session_id; /**< Unique over server restarts, always increasing. */
    char customer_id[kCustomerIdSize];
    double latitude;
    double longitude;
    char city[LOT_NAME_SIZE];
    char lot_name[LOT_NAME_SIZE];
    int64_t price_per_minute;
    int64_t started_at_ms; /**< Milliseconds since 1970-01-01 UTC. */
    int64_t ended_at_ms;   /**< Only for an end event. */
    int64_t duration_sec;  /**< Only for an end event. */
    int64_t fee;           /**< Only for an end event. */
};

}  // namespace parking

#endif
