/**
 * @file stop_signal.cpp
 * @brief Implementation of the stop signal descriptor.
 */
#include "stop_signal.hpp"

#include <sys/signalfd.h>

#include <csignal>

#include "system_failure.hpp"

namespace parking {

StopSignal::StopSignal()
{
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGTERM);
    sigaddset(&signals, SIGINT);
    if (sigprocmask(SIG_BLOCK, &signals, nullptr) == -1) {
        throw_errno("sigprocmask");
    }
    fd_.reset(signalfd(UniqueFd::kInvalid, &signals, SFD_NONBLOCK | SFD_CLOEXEC));
    if (!fd_.valid()) {
        throw_errno("signalfd");
    }
}

}  // namespace parking
