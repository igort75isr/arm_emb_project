/**
 * @file session_table.hpp
 * @brief Active parking sessions, keyed by customer identifier.
 */
#ifndef PARKING_SESSION_TABLE_HPP
#define PARKING_SESSION_TABLE_HPP

#include <chrono>
#include <string>
#include <unordered_map>

#include "parking_event.hpp"

namespace parking {

/** One vehicle that is currently parked. */
struct ParkingSession {
    ParkingEvent start;                               /**< The event that began it. */
    std::chrono::steady_clock::time_point started_at; /**< Not affected by clock changes. */
};

/** Holds at most one active session for each customer. */
class SessionTable {
public:
    /** @param capacity Largest number of sessions active at the same time. */
    explicit SessionTable(size_t capacity) : capacity_(capacity) {}

    bool full() const { return sessions_.size() >= capacity_; }

    /** @return The customer's active session, or nullptr. */
    const ParkingSession *find(const std::string &customer_id) const;

    void add(const std::string &customer_id, const ParkingSession &session);
    void remove(const std::string &customer_id);

private:
    size_t capacity_;
    std::unordered_map<std::string, ParkingSession> sessions_;
};

}  // namespace parking

#endif
