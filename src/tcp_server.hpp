/**
 * @file tcp_server.hpp
 * @brief Asynchronous TCP server based on epoll.
 */
#ifndef PARKING_TCP_SERVER_HPP
#define PARKING_TCP_SERVER_HPP

#include <cstdint>
#include <set>
#include <unordered_map>

#include "client_connection.hpp"
#include "request_handler.hpp"
#include "unique_fd.hpp"

namespace parking {

/** Accepts clients and passes their request lines to a RequestHandler. */
class TcpServer {
public:
    /**
     * @brief Starts listening on all interfaces.
     * @param port TCP port.
     * @param handler Receiver of the requests; must outlive the server.
     * @param stop_fd Descriptor that becomes readable when the server must stop.
     * @throws std::system_error when a socket operation fails.
     */
    TcpServer(uint16_t port, RequestHandler &handler, int stop_fd);

    /**
     * @brief Serves clients until the stop descriptor becomes readable.
     * @throws std::system_error when waiting for events fails.
     */
    void run();

private:
    void watch(int fd, uint32_t events);
    void accept_clients();
    void add_client(UniqueFd fd, const std::string &client_ip);
    void serve_client(int fd, uint32_t events);
    void close_client(int fd);
    void close_rejected_clients();
    int wait_time_ms() const;

    RequestHandler &handler_;
    int stop_fd_;
    UniqueFd listener_;
    UniqueFd epoll_;
    std::unordered_map<int, ClientConnection> clients_;
    std::set<int> rejected_clients_; /**< Clients with a close deadline. */
};

}  // namespace parking

#endif
