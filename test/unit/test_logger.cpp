#include <regex>

#include "check.hpp"
#include "logger.h"
#include "utc_time.h"

using parking_test::read_file;
using parking_test::TemporaryDirectory;

namespace {

std::string log_all_levels(ParkingLogLevel level)
{
    TemporaryDirectory directory;
    CHECK(parking_log_open("unit", level, directory.path().c_str(), false));
    parking_log(PARKING_LOG_ERROR, "first");
    parking_log(PARKING_LOG_WARNING, "second");
    parking_log(PARKING_LOG_INFO, "third %d", 3);
    parking_log_close();
    return read_file(directory.file("unit.log"));
}

}  // namespace

TEST(log_lines_have_timestamp_level_and_program)
{
    const std::regex expected(
        R"(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z ERROR   unit  first\n)"
        R"(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z WARNING unit  second\n)"
        R"(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z INFO    unit  third 3\n)");
    CHECK(std::regex_match(log_all_levels(PARKING_LOG_INFO), expected));
}

TEST(log_drops_messages_below_the_configured_level)
{
    const std::string warning = log_all_levels(PARKING_LOG_WARNING);
    CHECK(warning.find("first") != std::string::npos);
    CHECK(warning.find("second") != std::string::npos);
    CHECK(warning.find("third") == std::string::npos);
    const std::string error = log_all_levels(PARKING_LOG_ERROR);
    CHECK(error.find("first") != std::string::npos);
    CHECK(error.find("second") == std::string::npos);
}

TEST(log_message_cannot_add_a_second_line)
{
    TemporaryDirectory directory;
    CHECK(parking_log_open("unit", PARKING_LOG_INFO, directory.path().c_str(), false));
    parking_log(PARKING_LOG_INFO, "%s", "one\ntwo");
    parking_log_close();
    CHECK(read_file(directory.file("unit.log")).find("one?two\n") != std::string::npos);
}

TEST(log_open_fails_without_a_folder)
{
    CHECK(!parking_log_open("unit", PARKING_LOG_INFO, "/nonexistent", false));
}

TEST(utc_time_is_iso_8601)
{
    char text[UTC_TIME_SIZE];
    parking_format_utc(1000000000123, text);
    CHECK(std::string(text) == "2001-09-09T01:46:40.123Z");
}
