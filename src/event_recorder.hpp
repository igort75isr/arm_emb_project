/**
 * @file event_recorder.hpp
 * @brief Writes protocol events to a JSON Lines file in LOCAL_UT builds.
 *
 * In normal builds every function does nothing and returns true.
 */
#ifndef PARKING_EVENT_RECORDER_HPP
#define PARKING_EVENT_RECORDER_HPP

#include <string>

namespace parking {

/** @return false when the record could not be written. */
bool record_start(const std::string &client, double latitude, double longitude);
bool record_end(const std::string &client, long duration_seconds);
bool record_error(const std::string &client, const std::string &code);

}  // namespace parking

#endif
