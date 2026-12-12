/**
 * @file shared_memory.cpp
 * @brief Implementation of the shared memory.
 */
#include "shared_memory.hpp"

#include <fcntl.h>
#include <pthread.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>

#include <algorithm>
#include <atomic>
#include <csignal>
#include <new>

#include "logger.h"
#include "system_failure.hpp"

namespace parking {
namespace {

/** Marks memory that is ready for use; changes with the layout. */
constexpr uint32_t kMagic = 0x50524B32;
/** One table is in use while the other is filled. */
constexpr uint32_t kLotTables = 2;
constexpr mode_t kAccessMode = 0600;

void check_pthread(int result, const char *operation)
{
    if (result != 0) {
        throw std::system_error(result, std::generic_category(), operation);
    }
}

size_t size_of(int fd)
{
    struct stat status;
    if (fstat(fd, &status) == -1) {
        throw_errno("fstat shared memory");
    }
    return static_cast<size_t>(status.st_size);
}

}  // namespace

struct SharedMemory::Header {
    std::atomic<uint32_t> magic;
    uint32_t max_lots;
    uint32_t event_capacity;
    std::atomic<int32_t> database_pid;
    std::atomic<int64_t> server_start_id;
    pthread_mutex_t mutex;
    /** Number of set_lots() calls. The table in use is this number % kLotTables. */
    std::atomic<uint32_t> lots_version;
    uint32_t lot_count[kLotTables];
    /** Events ever added and removed. The difference is the number of queued events. */
    std::atomic<uint64_t> events_added;
    std::atomic<uint64_t> events_removed;
};

/** Holds the process-shared mutex for one scope. */
class SharedMemory::Lock {
public:
    explicit Lock(Header &header) : mutex_(header.mutex)
    {
        const int result = pthread_mutex_lock(&mutex_);
        if (result == EOWNERDEAD) {
            parking_log(PARKING_LOG_WARNING,
                        "a process died while using shared memory; continuing");
            check_pthread(pthread_mutex_consistent(&mutex_), "pthread_mutex_consistent");
        } else {
            check_pthread(result, "pthread_mutex_lock");
        }
    }
    ~Lock() { pthread_mutex_unlock(&mutex_); }
    Lock(const Lock &) = delete;
    Lock &operator=(const Lock &) = delete;

private:
    pthread_mutex_t &mutex_;
};

void SharedMemory::Unmapper::operator()(Header *header) const
{
    munmap(header, size);
}

SharedMemory::SharedMemory(std::string name, UniqueFd fd, size_t size)
    : name_(std::move(name)), fd_(std::move(fd)), header_(nullptr, Unmapper{size})
{
    void *memory =
        mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd_.get(), 0);
    if (memory == MAP_FAILED) {
        throw_errno("mmap shared memory");
    }
    header_.reset(static_cast<Header *>(memory));
}

SharedMemory SharedMemory::create(const std::string &name, size_t size, uint32_t max_lots)
{
    const size_t fixed_size = sizeof(Header) + kLotTables * max_lots * sizeof(ParkingLot);
    if (size < fixed_size + sizeof(ParkingEvent)) {
        throw std::runtime_error("shm_size_bytes is too small for max_lots");
    }
    const auto event_capacity =
        static_cast<uint32_t>((size - fixed_size) / sizeof(ParkingEvent));

    for (;;) {
        UniqueFd fd(shm_open(name.c_str(), O_RDWR | O_CREAT, kAccessMode));
        if (!fd.valid()) {
            throw_errno("shm_open " + name);
        }
        if (flock(fd.get(), LOCK_EX | LOCK_NB) == -1) {
            throw std::runtime_error("another server uses shared memory " + name);
        }
        const size_t old_size = size_of(fd.get());
        if (old_size == 0 && ftruncate(fd.get(), static_cast<off_t>(size)) == -1) {
            throw_errno("set shared memory size");
        }
        if (old_size != 0 && old_size != size) {
            parking_log(PARKING_LOG_WARNING,
                        "shared memory size changed; old memory is discarded");
            shm_unlink(name.c_str());
            continue;
        }
        SharedMemory memory(name, std::move(fd), size);
        if (!memory.is_current()) {
            continue;  // The previous server removed it after it was opened here.
        }
        if (!memory.is_valid()) {
            memory.initialize(max_lots, event_capacity);
        } else if (memory.header_->max_lots != max_lots) {
            parking_log(PARKING_LOG_WARNING,
                        "max_lots changed; old shared memory is discarded");
            memory.remove();
            continue;
        }
        return memory;
    }
}

std::optional<SharedMemory> SharedMemory::attach(const std::string &name)
{
    UniqueFd fd(shm_open(name.c_str(), O_RDWR, kAccessMode));
    if (!fd.valid()) {
        return std::nullopt;
    }
    const size_t size = size_of(fd.get());
    if (size < sizeof(Header)) {
        return std::nullopt;
    }
    SharedMemory memory(name, std::move(fd), size);
    if (!memory.is_valid()) {
        return std::nullopt;
    }
    return memory;
}

bool SharedMemory::is_valid() const
{
    return header_->magic.load(std::memory_order_acquire) == kMagic;
}

void SharedMemory::initialize(uint32_t max_lots, uint32_t event_capacity)
{
    Header *header = new (header_.get()) Header{};
    header->max_lots = max_lots;
    header->event_capacity = event_capacity;

    pthread_mutexattr_t attributes;
    check_pthread(pthread_mutexattr_init(&attributes), "pthread_mutexattr_init");
    check_pthread(pthread_mutexattr_setpshared(&attributes, PTHREAD_PROCESS_SHARED),
                  "pthread_mutexattr_setpshared");
    check_pthread(pthread_mutexattr_setrobust(&attributes, PTHREAD_MUTEX_ROBUST),
                  "pthread_mutexattr_setrobust");
    check_pthread(pthread_mutex_init(&header->mutex, &attributes), "pthread_mutex_init");
    pthread_mutexattr_destroy(&attributes);

    header->magic.store(kMagic, std::memory_order_release);
}

ParkingLot *SharedMemory::lot_table(uint32_t index) const
{
    return reinterpret_cast<ParkingLot *>(header_.get() + 1) + index * header_->max_lots;
}

ParkingEvent *SharedMemory::event_slots() const
{
    return reinterpret_cast<ParkingEvent *>(lot_table(kLotTables));
}

bool SharedMemory::is_current() const
{
    const UniqueFd named(shm_open(name_.c_str(), O_RDONLY, kAccessMode));
    struct stat mine;
    struct stat current;
    return named.valid() && fstat(fd_.get(), &mine) == 0 &&
           fstat(named.get(), &current) == 0 && mine.st_ino == current.st_ino;
}

void SharedMemory::remove() const
{
    if (shm_unlink(name_.c_str()) == -1) {
        parking_log(PARKING_LOG_WARNING, "cannot remove shared memory %s", name_.c_str());
    }
}

void SharedMemory::set_lots(const std::vector<ParkingLot> &lots)
{
    const size_t count = std::min<size_t>(lots.size(), header_->max_lots);
    if (count < lots.size()) {
        parking_log(PARKING_LOG_WARNING, "%zu parking lots do not fit in shared memory",
                    lots.size() - count);
    }
    const Lock lock(*header_);
    const uint32_t version = header_->lots_version + 1;
    const uint32_t table = version % kLotTables;
    std::copy_n(lots.begin(), count, lot_table(table));
    header_->lot_count[table] = static_cast<uint32_t>(count);
    header_->lots_version = version;
}

void SharedMemory::with_lots(
    const std::function<void(const ParkingLot *, size_t)> &visitor) const
{
    const Lock lock(*header_);
    const uint32_t table = header_->lots_version % kLotTables;
    visitor(lot_table(table), header_->lot_count[table]);
}

bool SharedMemory::push(const ParkingEvent &event)
{
    const Lock lock(*header_);
    const uint64_t added = header_->events_added;
    if (added - header_->events_removed == header_->event_capacity) {
        return false;
    }
    event_slots()[added % header_->event_capacity] = event;
    header_->events_added = added + 1;
    return true;
}

std::vector<ParkingEvent> SharedMemory::events() const
{
    const Lock lock(*header_);
    const uint64_t added = header_->events_added;
    std::vector<ParkingEvent> result;
    for (uint64_t i = header_->events_removed; i != added; i++) {
        result.push_back(event_slots()[i % header_->event_capacity]);
    }
    return result;
}

void SharedMemory::pop(size_t count)
{
    const Lock lock(*header_);
    const uint64_t removed = header_->events_removed;
    header_->events_removed =
        removed + std::min<uint64_t>(count, header_->events_added - removed);
}

size_t SharedMemory::event_count() const
{
    const Lock lock(*header_);
    return static_cast<size_t>(header_->events_added - header_->events_removed);
}

void SharedMemory::set_server_start_id(int64_t id)
{
    header_->server_start_id.store(id);
}

int64_t SharedMemory::server_start_id() const
{
    return header_->server_start_id.load();
}

void SharedMemory::set_database_pid(int32_t pid)
{
    header_->database_pid.store(pid);
}

bool SharedMemory::database_running() const
{
    const pid_t pid = header_->database_pid.load();
    return pid > 0 && kill(pid, 0) == 0;
}

}  // namespace parking
