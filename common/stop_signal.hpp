/**
 * @file stop_signal.hpp
 * @brief Delivers SIGTERM and SIGINT through a file descriptor.
 */
#ifndef PARKING_STOP_SIGNAL_HPP
#define PARKING_STOP_SIGNAL_HPP

#include "unique_fd.hpp"

namespace parking {

/** Blocks the stop signals so that epoll can wait for them. */
class StopSignal {
public:
    /** @throws std::system_error when the signals cannot be redirected. */
    StopSignal();

    /** @return A descriptor that becomes readable on SIGTERM or SIGINT. */
    int fd() const { return fd_.get(); }

private:
    UniqueFd fd_;
};

}  // namespace parking

#endif
