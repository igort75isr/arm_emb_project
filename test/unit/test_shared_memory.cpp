#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#include <cstring>
#include <functional>

#include "check.hpp"
#include "pid_file.h"
#include "shared_memory.hpp"

using parking::ParkingEvent;
using parking::SharedMemory;

namespace {

constexpr size_t kSize = 8192;
constexpr uint32_t kMaxLots = 4;

/** Gives each test its own memory and removes it afterwards. */
class MemoryName {
public:
    MemoryName() : name_("/parking-unit-" + std::to_string(getpid())) {}
    ~MemoryName()
    {
        if (const auto memory = SharedMemory::attach(name_)) {
            memory->remove();
        }
    }
    operator const std::string &() const { return name_; }

private:
    std::string name_;
};

ParkingEvent event(int64_t id)
{
    ParkingEvent result{};
    result.session_id = id;
    return result;
}

size_t lot_count(const SharedMemory &memory)
{
    size_t result = 0;
    memory.with_lots([&](const ParkingLot *, size_t count) { result = count; });
    return result;
}

/** Runs @p action in a child process and requires that a signal ends it. */
void die_during(const std::function<void()> &action)
{
    const pid_t child = fork();
    if (child == 0) {
        signal(SIGSEGV, SIG_DFL);
        signal(SIGBUS, SIG_DFL);
        action();
        _exit(0);
    }
    int status = 0;
    CHECK(child > 0 && waitpid(child, &status, 0) == child);
    CHECK(WIFSIGNALED(status));
}

/** Makes one whole page inside the object unreadable, so copying it fails halfway. */
void block_page_inside(const void *begin, size_t size)
{
    const auto page = static_cast<uintptr_t>(sysconf(_SC_PAGESIZE));
    const uintptr_t address =
        (reinterpret_cast<uintptr_t>(begin) + size / 2) / page * page;
    mprotect(reinterpret_cast<void *>(address), page, PROT_NONE);
}

}  // namespace

TEST(lots_are_visible_in_another_mapping)
{
    const MemoryName name;
    CHECK(!SharedMemory::attach(name));
    SharedMemory server = SharedMemory::create(name, kSize, kMaxLots);
    auto database = SharedMemory::attach(name);
    CHECK(database.has_value());

    ParkingLot lot{};
    std::strcpy(lot.name, "Port");
    lot.price_per_minute = 30;
    database->set_lots({lot});
    bool visited = false;
    server.with_lots([&](const ParkingLot *lots, size_t count) {
        visited = count == 1 && lots[0].price_per_minute == 30 &&
                  std::string(lots[0].name) == "Port";
    });
    CHECK(visited);
    database->set_lots(std::vector<ParkingLot>(kMaxLots + 1));
    CHECK(lot_count(server) == kMaxLots);
}

TEST(event_queue_keeps_order_and_refuses_when_full)
{
    const MemoryName name;
    SharedMemory memory = SharedMemory::create(name, kSize, kMaxLots);
    int64_t next = 0;
    while (memory.push(event(next))) {
        next++;
    }
    CHECK(next > 2 && memory.event_count() == static_cast<size_t>(next));
    memory.pop(2);
    CHECK(memory.push(event(next)) && memory.push(event(next + 1)));
    CHECK(!memory.push(event(next + 2)));
    const auto events = memory.events();
    for (size_t i = 0; i < events.size(); i++) {
        CHECK(events[i].session_id == static_cast<int64_t>(i) + 2);
    }
    memory.pop(events.size() + 5);
    CHECK(memory.event_count() == 0);
}

TEST(second_server_cannot_use_the_same_memory)
{
    const MemoryName name;
    const SharedMemory memory = SharedMemory::create(name, kSize, kMaxLots);
    bool refused = false;
    try {
        SharedMemory::create(name, kSize, kMaxLots);
    } catch (const std::runtime_error &) {
        refused = true;
    }
    CHECK(refused);
}

TEST(next_server_keeps_unread_events)
{
    const MemoryName name;
    {
        SharedMemory memory = SharedMemory::create(name, kSize, kMaxLots);
        CHECK(memory.push(event(42)));
    }
    const SharedMemory memory = SharedMemory::create(name, kSize, kMaxLots);
    CHECK(memory.events().size() == 1 && memory.events()[0].session_id == 42);
}

TEST(removed_memory_is_not_current)
{
    const MemoryName name;
    const SharedMemory memory = SharedMemory::create(name, kSize, kMaxLots);
    CHECK(memory.is_current());
    memory.remove();
    CHECK(!memory.is_current());
}

TEST(memory_stays_usable_when_a_process_dies_with_the_lock)
{
    const MemoryName name;
    SharedMemory memory = SharedMemory::create(name, kSize, kMaxLots);
    const pid_t child = fork();
    if (child == 0) {
        memory.with_lots([](const ParkingLot *, size_t) { _exit(0); });
    }
    CHECK(child > 0 && waitpid(child, nullptr, 0) == child);
    CHECK(memory.push(event(1)));
    CHECK(memory.event_count() == 1);
}

TEST(lots_stay_complete_when_a_process_dies_while_replacing_them)
{
    constexpr uint32_t kManyLots = 200;
    const MemoryName name;
    SharedMemory memory = SharedMemory::create(name, 1 << 20, kManyLots);
    ParkingLot old_lot{};
    old_lot.price_per_minute = 1;
    memory.set_lots(std::vector<ParkingLot>(3, old_lot));

    die_during([&] {
        ParkingLot new_lot{};
        new_lot.price_per_minute = 2;
        const std::vector<ParkingLot> lots(kManyLots, new_lot);
        block_page_inside(lots.data(), lots.size() * sizeof(ParkingLot));
        memory.set_lots(lots);
    });

    int64_t total = 0;
    memory.with_lots([&](const ParkingLot *lots, size_t count) {
        for (size_t i = 0; i < count; i++) {
            total += lots[i].price_per_minute;
        }
    });
    CHECK(lot_count(memory) == 3 && total == 3);
    memory.set_lots(std::vector<ParkingLot>(2, old_lot));
    CHECK(lot_count(memory) == 2);
}

TEST(event_queue_stays_complete_when_a_process_dies_while_adding)
{
    const MemoryName name;
    SharedMemory memory = SharedMemory::create(name, kSize, kMaxLots);
    CHECK(memory.push(event(1)));
    die_during([&] {
        void *page = mmap(nullptr, sizeof(ParkingEvent), PROT_NONE,
                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        memory.push(*static_cast<const ParkingEvent *>(page));
    });
    CHECK(memory.push(event(2)));
    const auto events = memory.events();
    CHECK(events.size() == 2 && events[0].session_id == 1 && events[1].session_id == 2);
}

TEST(memory_must_have_room_for_an_event)
{
    const MemoryName name;
    bool refused = false;
    try {
        SharedMemory::create(name, 100, kMaxLots);
    } catch (const std::runtime_error &) {
        refused = true;
    }
    CHECK(refused);
}

TEST(pid_file_shows_only_a_living_owner)
{
    parking_test::TemporaryDirectory directory;
    const std::string path = directory.file("test.pid");
    CHECK(pid_file_owner(path.c_str()) == 0);
    int ready[2];
    int finish[2];
    CHECK(pipe(ready) == 0 && pipe(finish) == 0);
    const pid_t child = fork();
    if (child == 0) {
        close(finish[1]);
        char byte = pid_file_lock(path.c_str()) >= 0 ? 'y' : 'n';
        (void)!write(ready[1], &byte, 1);
        (void)!read(finish[0], &byte, 1);
        _exit(0);
    }
    char locked = 'n';
    CHECK(read(ready[0], &locked, 1) == 1 && locked == 'y');
    CHECK(pid_file_owner(path.c_str()) == child);
    close(finish[1]);
    CHECK(waitpid(child, nullptr, 0) == child);
    CHECK(pid_file_owner(path.c_str()) == 0);
    for (const int fd : {ready[0], ready[1], finish[0]}) {
        close(fd);
    }
}
