#include "check.hpp"
#include "session_id_source.hpp"

using parking::SessionIdSource;
using parking_test::read_file;
using parking_test::TemporaryDirectory;
using parking_test::write_file;

namespace {

constexpr int64_t kNow = 1800000000000000;

bool is_refused(const std::string &path)
{
    try {
        SessionIdSource source(path, kNow);
    } catch (const std::runtime_error &) {
        return true;
    }
    return false;
}

}  // namespace

TEST(session_ids_increase_by_one)
{
    TemporaryDirectory directory;
    SessionIdSource source(directory.file("next"), kNow);
    CHECK(source.peek() == kNow);
    for (int64_t i = 0; i < 5000; i++) {
        CHECK(source.take() == kNow + i);
    }
}

TEST(session_ids_increase_after_restart_with_the_clock_set_back)
{
    TemporaryDirectory directory;
    int64_t last = 0;
    for (const int64_t clock : {kNow, kNow - 1000000000, int64_t{1}, kNow}) {
        SessionIdSource source(directory.file("next"), clock);
        CHECK(source.peek() > last);
        CHECK(source.take() > last);
        last = source.take();
    }
}

TEST(session_ids_are_reserved_before_use)
{
    TemporaryDirectory directory;
    const SessionIdSource source(directory.file("next"), kNow);
    CHECK(read_file(directory.file("next")) ==
          std::to_string(kNow + SessionIdSource::kBlockSize) + "\n");
}

TEST(damaged_session_id_file_is_refused)
{
    TemporaryDirectory directory;
    for (const char *content : {"", "abc", "0", "-5", "9223372036854775807",
                                "99999999999999999999"}) {
        write_file(directory.file("next"), content);
        CHECK(is_refused(directory.file("next")));
    }
    CHECK(is_refused("/nonexistent/next"));
}
