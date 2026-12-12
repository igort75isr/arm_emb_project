/**
 * @file unique_fd.hpp
 * @brief Owner of a POSIX file descriptor.
 */
#ifndef PARKING_UNIQUE_FD_HPP
#define PARKING_UNIQUE_FD_HPP

#include <unistd.h>

#include <utility>

namespace parking {

/** Closes its file descriptor when it goes out of scope. Movable, not copyable. */
class UniqueFd {
public:
    static constexpr int kInvalid = -1;

    UniqueFd() = default;
    explicit UniqueFd(int fd) : fd_(fd) {}
    UniqueFd(const UniqueFd &) = delete;
    UniqueFd &operator=(const UniqueFd &) = delete;
    UniqueFd(UniqueFd &&other) noexcept : fd_(std::exchange(other.fd_, kInvalid)) {}
    UniqueFd &operator=(UniqueFd &&other) noexcept
    {
        if (this != &other) {
            reset(std::exchange(other.fd_, kInvalid));
        }
        return *this;
    }
    ~UniqueFd() { reset(); }

    int get() const { return fd_; }
    bool valid() const { return fd_ != kInvalid; }

    /** Closes the current descriptor and takes ownership of @p fd. */
    void reset(int fd = kInvalid)
    {
        if (fd_ != kInvalid) {
            ::close(fd_);
        }
        fd_ = fd;
    }

private:
    int fd_ = kInvalid;
};

}  // namespace parking

#endif
