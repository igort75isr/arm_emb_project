/**
 * @file tcp_server.cpp
 * @brief Implementation of the epoll server.
 */
#include "tcp_server.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/epoll.h>
#include <sys/socket.h>

#include <array>
#include <cerrno>
#include <cstring>
#include <utility>

#include "logger.h"
#include "system_failure.hpp"

namespace parking {
namespace {

constexpr size_t kMaxClients = 1024;
constexpr size_t kMaxEvents = 64;
constexpr int kWaitForever = -1;
constexpr int kRejectedClientCheckMs = 100;

UniqueFd open_listener(uint16_t port)
{
    UniqueFd listener(socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0));
    if (!listener.valid()) {
        throw_errno("socket");
    }
    const int reuse_address = 1;
    if (setsockopt(listener.get(), SOL_SOCKET, SO_REUSEADDR, &reuse_address,
                   sizeof(reuse_address)) == -1) {
        throw_errno("setsockopt(SO_REUSEADDR)");
    }
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);
    if (bind(listener.get(), reinterpret_cast<const sockaddr *>(&address),
             sizeof(address)) == -1) {
        throw_errno("bind");
    }
    if (listen(listener.get(), SOMAXCONN) == -1) {
        throw_errno("listen");
    }
    return listener;
}

}  // namespace

TcpServer::TcpServer(uint16_t port, RequestHandler &handler, int stop_fd)
    : handler_(handler), stop_fd_(stop_fd), listener_(open_listener(port)),
      epoll_(epoll_create1(EPOLL_CLOEXEC))
{
    if (!epoll_.valid()) {
        throw_errno("epoll_create1");
    }
    watch(listener_.get(), EPOLLIN);
    watch(stop_fd_, EPOLLIN);
}

void TcpServer::watch(int fd, uint32_t events)
{
    epoll_event event{};
    event.events = events;
    event.data.fd = fd;
    if (epoll_ctl(epoll_.get(), EPOLL_CTL_ADD, fd, &event) == -1) {
        throw_errno("epoll_ctl(ADD)");
    }
}

void TcpServer::run()
{
    std::array<epoll_event, kMaxEvents> events;
    for (;;) {
        const int count = epoll_wait(epoll_.get(), events.data(),
                                     static_cast<int>(events.size()), wait_time_ms());
        if (count == -1) {
            if (errno == EINTR) {
                continue;
            }
            throw_errno("epoll_wait");
        }
        for (int i = 0; i < count; i++) {
            const int fd = events[static_cast<size_t>(i)].data.fd;
            if (fd == stop_fd_) {
                return;
            }
            if (fd == listener_.get()) {
                accept_clients();
            } else {
                serve_client(fd, events[static_cast<size_t>(i)].events);
            }
        }
        close_rejected_clients();
    }
}

int TcpServer::wait_time_ms() const
{
    return rejected_clients_.empty() ? kWaitForever : kRejectedClientCheckMs;
}

void TcpServer::close_rejected_clients()
{
    const auto now = std::chrono::steady_clock::now();
    const std::set<int> candidates = rejected_clients_;
    for (const int fd : candidates) {
        if (clients_.at(fd).close_deadline() <= now) {
            close_client(fd);
        }
    }
}

void TcpServer::close_client(int fd)
{
    const auto entry = clients_.find(fd);
    parking_log(PARKING_LOG_INFO, "client disconnected client=%s",
                entry->second.client_ip().c_str());
    rejected_clients_.erase(fd);
    clients_.erase(entry);
}

void TcpServer::accept_clients()
{
    for (;;) {
        sockaddr_in peer{};
        socklen_t peer_length = sizeof(peer);
        UniqueFd fd(accept4(listener_.get(), reinterpret_cast<sockaddr *>(&peer),
                            &peer_length, SOCK_NONBLOCK | SOCK_CLOEXEC));
        if (!fd.valid()) {
            if (errno == EINTR) {
                continue;
            }
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                parking_log(PARKING_LOG_ERROR, "accept failed: %s", std::strerror(errno));
            }
            return;
        }
        std::array<char, INET_ADDRSTRLEN> client_ip{};
        if (inet_ntop(AF_INET, &peer.sin_addr, client_ip.data(), client_ip.size()) ==
            nullptr) {
            parking_log(PARKING_LOG_ERROR, "inet_ntop failed: %s", std::strerror(errno));
            continue;
        }
        add_client(std::move(fd), client_ip.data());
    }
}

void TcpServer::add_client(UniqueFd fd, const std::string &client_ip)
{
    if (clients_.size() >= kMaxClients) {
        parking_log(PARKING_LOG_WARNING, "connection rejected, client limit reached client=%s",
                    client_ip.c_str());
        return;
    }
    const int raw_fd = fd.get();
    const auto client =
        clients_.emplace(raw_fd, ClientConnection(std::move(fd), client_ip)).first;
    try {
        watch(raw_fd, client->second.wanted_events());
    } catch (const std::system_error &error) {
        parking_log(PARKING_LOG_ERROR, "%s", error.what());
        clients_.erase(client);
        return;
    }
    parking_log(PARKING_LOG_INFO, "client connected client=%s", client_ip.c_str());
}

void TcpServer::serve_client(int fd, uint32_t events)
{
    const auto entry = clients_.find(fd);
    if (entry == clients_.end()) {
        return;
    }
    ClientConnection &client = entry->second;

    bool keep = (events & (EPOLLERR | EPOLLHUP)) == 0;
    if (keep && (events & EPOLLIN) != 0) {
        keep = client.on_readable(handler_);
    }
    if (keep && (events & EPOLLOUT) != 0) {
        keep = client.on_writable();
    }
    if (keep && client.close_deadline()) {
        rejected_clients_.insert(fd);
    }
    if (keep && !client.finished()) {
        epoll_event event{};
        event.events = client.wanted_events();
        event.data.fd = fd;
        if (epoll_ctl(epoll_.get(), EPOLL_CTL_MOD, fd, &event) == 0) {
            return;
        }
        parking_log(PARKING_LOG_ERROR, "epoll_ctl(MOD) failed: %s", std::strerror(errno));
    }
    close_client(fd);
}

}  // namespace parking
