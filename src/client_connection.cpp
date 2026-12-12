/**
 * @file client_connection.cpp
 * @brief Implementation of the client connection.
 */
#include "client_connection.hpp"

#include <sys/epoll.h>
#include <sys/socket.h>

#include <array>
#include <cerrno>
#include <cstring>
#include <utility>

#include "logger.h"

namespace parking {
namespace {

constexpr size_t kMaxInput = 2047;
constexpr size_t kMaxOutput = 4096;
/** How long a client with a too-long request may keep its connection. */
constexpr std::chrono::seconds kRejectedClientTimeout{2};

bool would_block()
{
    return errno == EAGAIN || errno == EWOULDBLOCK;
}

}  // namespace

ClientConnection::ClientConnection(UniqueFd fd, std::string client_ip)
    : fd_(std::move(fd)), client_ip_(std::move(client_ip))
{
}

bool ClientConnection::on_readable(RequestHandler &handler)
{
    std::array<char, kMaxInput> buffer;
    for (;;) {
        const ssize_t received =
            recv(fd_.get(), buffer.data(), kMaxInput - input_.size(), 0);
        if (received > 0) {
            if (!consume(buffer.data(), static_cast<size_t>(received), handler)) {
                return false;
            }
            if (close_deadline_) {
                // A client that never stops sending must not block the others.
                return true;
            }
        } else if (received == 0) {
            close_after_write_ = true;
            return true;
        } else if (would_block()) {
            return true;
        } else if (errno != EINTR) {
            parking_log(PARKING_LOG_WARNING, "recv failed client=%s: %s",
                        client_ip_.c_str(), std::strerror(errno));
            return false;
        }
    }
}

bool ClientConnection::on_writable()
{
    while (!output_.empty()) {
        const ssize_t sent =
            send(fd_.get(), output_.data(), output_.size(), MSG_NOSIGNAL);
        if (sent > 0) {
            output_.erase(0, static_cast<size_t>(sent));
        } else if (sent == -1 && would_block()) {
            return true;
        } else if (sent == 0 || errno != EINTR) {
            parking_log(PARKING_LOG_WARNING, "send failed client=%s: %s",
                        client_ip_.c_str(), std::strerror(errno));
            return false;
        }
    }
    if (close_deadline_ && shutdown(fd_.get(), SHUT_WR) == -1) {
        return false;
    }
    return true;
}

uint32_t ClientConnection::wanted_events() const
{
    uint32_t events = close_after_write_ ? 0U : EPOLLIN | EPOLLRDHUP;
    if (!output_.empty()) {
        events |= EPOLLOUT;
    }
    return events;
}

/**
 * Closing a socket with unread input would discard the error reply on its way to
 * the client. After a too-long request the rest of the input is therefore read
 * and dropped until the client closes the connection or the deadline passes.
 */
bool ClientConnection::consume(const char *data, size_t length, RequestHandler &handler)
{
    if (close_deadline_) {
        return true;
    }
    input_.append(data, length);
    if (!process_lines(handler)) {
        return false;
    }
    if (input_.size() == kMaxInput) {
        close_deadline_ = std::chrono::steady_clock::now() + kRejectedClientTimeout;
        input_.clear();
        return queue(handler.reject_too_long(client_ip_));
    }
    return true;
}

bool ClientConnection::process_lines(RequestHandler &handler)
{
    size_t newline;
    while ((newline = input_.find('\n')) != std::string::npos) {
        const std::string line = input_.substr(0, newline);
        input_.erase(0, newline + 1);
        if (!queue(handler.handle(client_ip_, line))) {
            return false;
        }
    }
    return true;
}

bool ClientConnection::queue(const std::optional<std::string> &reply)
{
    if (!reply || output_.size() + reply->size() > kMaxOutput) {
        return false;
    }
    output_ += *reply;
    return true;
}

}  // namespace parking
