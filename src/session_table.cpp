/**
 * @file session_table.cpp
 * @brief Implementation of the active session table.
 */
#include "session_table.hpp"

namespace parking {

const ParkingSession *SessionTable::find(const std::string &customer_id) const
{
    const auto entry = sessions_.find(customer_id);
    return entry == sessions_.end() ? nullptr : &entry->second;
}

void SessionTable::add(const std::string &customer_id, const ParkingSession &session)
{
    sessions_.emplace(customer_id, session);
}

void SessionTable::remove(const std::string &customer_id)
{
    sessions_.erase(customer_id);
}

}  // namespace parking
