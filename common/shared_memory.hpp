/**
 * @file shared_memory.hpp
 * @brief Shared memory between the TCP server and the database process.
 *
 * It holds the current parking lots, written by the database, and a queue of
 * parking events, written by the server. One process-shared mutex protects both.
 * The mutex is robust: when a process dies while holding it, the other process
 * can continue. Every change becomes visible with one single write after the new data is
 * complete, so a process that dies halfway leaves the previous state.
 *
 * The server owns the memory: it creates it at startup and removes it at shutdown.
 * Events that the database did not read stay in the memory, and the next server
 * start keeps them.
 */
#ifndef PARKING_SHARED_MEMORY_HPP
#define PARKING_SHARED_MEMORY_HPP

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "parking_event.hpp"
#include "unique_fd.hpp"

namespace parking {

/** One mapping of the shared memory. */
class SharedMemory {
public:
    /**
     * @brief Creates the memory, or takes over what a stopped server left.
     * @param name POSIX shared memory name, such as "/parking_shm".
     * @param size Size in bytes.
     * @param max_lots Room for this many lots; events use the rest.
     * @throws std::system_error on a system failure.
     * @throws std::runtime_error when another server uses the memory or the size is
     *         too small.
     */
    static SharedMemory create(const std::string &name, size_t size, uint32_t max_lots);

    /**
     * @brief Opens the memory that a server created.
     * @return No value when there is no usable memory.
     */
    static std::optional<SharedMemory> attach(const std::string &name);

    /** @return false when the name now refers to other memory or to none. */
    bool is_current() const;

    /** Removes the name. The memory disappears when no process uses it. */
    void remove() const;

    /** Replaces all parking lots. Lots above the maximum are not stored. */
    void set_lots(const std::vector<ParkingLot> &lots);

    /** Calls @p visitor with the lots while the memory is locked. */
    void with_lots(const std::function<void(const ParkingLot *, size_t)> &visitor) const;

    /** Adds an event to the queue. @return false when the queue is full. */
    bool push(const ParkingEvent &event);

    /** @return A copy of all queued events, oldest first. */
    std::vector<ParkingEvent> events() const;

    /** Removes the @p count oldest events. */
    void pop(size_t count);

    /** @return Number of queued events. */
    size_t event_count() const;

    /** Identifies a server start; also the smallest session id of that server. */
    void set_server_start_id(int64_t id);
    int64_t server_start_id() const;

    /** Tells the server which process reads the events (0 for none). */
    void set_database_pid(int32_t pid);
    /** @return true when the process that reads the events is alive. */
    bool database_running() const;

private:
    struct Header;
    struct Unmapper {
        size_t size;
        void operator()(Header *header) const;
    };
    class Lock;

    SharedMemory(std::string name, UniqueFd fd, size_t size);
    bool is_valid() const;
    void initialize(uint32_t max_lots, uint32_t event_capacity);
    ParkingLot *lot_table(uint32_t index) const;
    ParkingEvent *event_slots() const;

    std::string name_;
    UniqueFd fd_; /**< The server holds a file lock on it while it runs. */
    std::unique_ptr<Header, Unmapper> header_;
};

}  // namespace parking

#endif
