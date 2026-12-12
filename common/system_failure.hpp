/**
 * @file system_failure.hpp
 * @brief Reports failed system calls as exceptions.
 */
#ifndef PARKING_SYSTEM_FAILURE_HPP
#define PARKING_SYSTEM_FAILURE_HPP

#include <cerrno>
#include <string>
#include <system_error>

namespace parking {

/** Throws std::system_error for the current errno. */
[[noreturn]] inline void throw_errno(const std::string &operation)
{
    throw std::system_error(errno, std::generic_category(), operation);
}

}  // namespace parking

#endif
