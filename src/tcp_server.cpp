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
#include <cstdio>
#include <iostream>
#include <system_error>
#include <utility>

namespace parking {
namespace {

constexpr size_t kMaxClients = 1024;
constexpr size_t kMaxEvents = 64;
constexpr int kWaitForever = -1;

[[noreturn]] void throw_errno(const char *operation)
{
    throw std::system_error(errno, std::generic_category(), operation);
}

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

TcpServer::TcpServer(uint16_t port, RequestHandler &handler)
    : handler_(handler), listener_(open_listener(port)),
      epoll_(epoll_create1(EPOLL_CLOEXEC))
{
    if (!epoll_.valid()) {
        throw_errno("epoll_create1");
    }
    watch(listener_.get(), EPOLLIN);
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
                                     static_cast<int>(events.size()), kWaitForever);
        if (count == -1) {
            if (errno == EINTR) {
                continue;
            }
            throw_errno("epoll_wait");
        }
        for (int i = 0; i < count; i++) {
            const int fd = events[static_cast<size_t>(i)].data.fd;
            if (fd == listener_.get()) {
                accept_clients();
            } else {
                serve_client(fd, events[static_cast<size_t>(i)].events);
            }
        }
    }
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
                perror("accept");
            }
            return;
        }
        std::array<char, INET_ADDRSTRLEN> client_ip{};
        if (inet_ntop(AF_INET, &peer.sin_addr, client_ip.data(), client_ip.size()) ==
            nullptr) {
            perror("inet_ntop");
            continue;
        }
        add_client(std::move(fd), client_ip.data());
    }
}

void TcpServer::add_client(UniqueFd fd, const std::string &client_ip)
{
    if (clients_.size() >= kMaxClients) {
        std::cerr << "Maximum client count reached; rejecting connection" << std::endl;
        return;
    }
    const int raw_fd = fd.get();
    const auto client =
        clients_.emplace(raw_fd, ClientConnection(std::move(fd), client_ip)).first;
    try {
        watch(raw_fd, client->second.wanted_events());
    } catch (const std::system_error &error) {
        std::cerr << error.what() << std::endl;
        clients_.erase(client);
        return;
    }
    std::cout << "[CONNECTED] client=" << client_ip << " fd=" << raw_fd << std::endl;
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
    if (keep && !client.finished()) {
        epoll_event event{};
        event.events = client.wanted_events();
        event.data.fd = fd;
        if (epoll_ctl(epoll_.get(), EPOLL_CTL_MOD, fd, &event) == 0) {
            return;
        }
        perror("epoll_ctl(MOD)");
    }
    std::cout << "[DISCONNECTED] client=" << client.client_ip() << " fd=" << fd
              << std::endl;
    clients_.erase(entry);
}

}  // namespace parking
