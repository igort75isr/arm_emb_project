/**
 * @file client_connection.hpp
 * @brief Buffers and socket of one connected client.
 */
#ifndef PARKING_CLIENT_CONNECTION_HPP
#define PARKING_CLIENT_CONNECTION_HPP

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include "request_handler.hpp"
#include "unique_fd.hpp"

namespace parking {

/** A non-blocking client connection driven by epoll events. */
class ClientConnection {
public:
    /**
     * @param fd Connected, non-blocking socket.
     * @param client_ip IPv4 address reported by the TCP connection.
     */
    ClientConnection(UniqueFd fd, std::string client_ip);

    const std::string &client_ip() const { return client_ip_; }

    /**
     * @brief Reads available input and queues the replies.
     * @return false when the connection must be closed now.
     */
    bool on_readable(RequestHandler &handler);

    /**
     * @brief Sends as much queued output as the socket accepts.
     * @return false when the connection must be closed now.
     */
    bool on_writable();

    /** @return true when the peer finished and all replies were sent. */
    bool finished() const { return close_after_write_ && output_.empty(); }

    /**
     * @brief Tells when a connection with a too-long request must be closed.
     *
     * Until then the client can read the error reply and close the connection itself.
     *
     * @return No value for a connection without a too-long request.
     */
    std::optional<std::chrono::steady_clock::time_point> close_deadline() const
    {
        return close_deadline_;
    }

    /** @return The epoll events this connection waits for. */
    uint32_t wanted_events() const;

private:
    bool consume(const char *data, size_t length, RequestHandler &handler);
    bool process_lines(RequestHandler &handler);
    bool queue(const std::optional<std::string> &reply);

    UniqueFd fd_;
    std::string client_ip_;
    std::string input_;
    std::string output_;
    /** Set when a request was too long; further input is dropped. */
    std::optional<std::chrono::steady_clock::time_point> close_deadline_;
    bool close_after_write_ = false; /**< The peer sends no more data. */
};

}  // namespace parking

#endif
