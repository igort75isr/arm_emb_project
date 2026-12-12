#include "check.hpp"
#include "config.h"

using parking_test::TemporaryDirectory;
using parking_test::write_file;

namespace {

bool load(const std::string &content, ParkingConfig &config, std::string &error)
{
    TemporaryDirectory directory;
    write_file(directory.file("test.conf"), content);
    char message[CONFIG_ERROR_SIZE] = "";
    const bool loaded =
        parking_config_load(directory.file("test.conf").c_str(), &config, message);
    error = message;
    return loaded;
}

}  // namespace

TEST(config_reads_values_and_keeps_defaults)
{
    ParkingConfig config;
    std::string error;
    CHECK(load("# comment\n\n port = 6001 \nlog_level=warning\nlog_to_journal = no\n"
               "currency = EUR\n",
               config, error));
    CHECK(config.port == 6001);
    CHECK(config.log_level == PARKING_LOG_WARNING);
    CHECK(!config.log_to_journal);
    CHECK(std::string(config.currency) == "EUR");
    CHECK(config.max_lots == 256);
}

TEST(config_folders_are_relative_to_the_config_file)
{
    TemporaryDirectory directory;
    write_file(directory.file("test.conf"), "data_dir = a/b\nlog_dir = a/logs\n");
    ParkingConfig config;
    char error[CONFIG_ERROR_SIZE];
    CHECK(parking_config_load(directory.file("test.conf").c_str(), &config, error));
    const std::filesystem::path root = std::filesystem::canonical(directory.path());
    CHECK(config.db_file == (root / "a/b/parking.db").string());
    CHECK(std::filesystem::is_directory(root / "a/b"));
    CHECK(std::filesystem::is_directory(root / "a/logs"));
}

TEST(config_rejects_bad_lines)
{
    ParkingConfig config;
    std::string error;
    for (const char *line : {"port = 0", "port = 70000", "port = 12x", "port", "port =",
                             "unknown = 1", "log_level = loud", "log_to_journal = 1"}) {
        CHECK(!load(std::string("# first\n") + line + "\n", config, error));
        CHECK(error.find("line 2") != std::string::npos);
    }
}

TEST(config_file_must_exist)
{
    ParkingConfig config;
    char error[CONFIG_ERROR_SIZE] = "";
    CHECK(!parking_config_load("/nonexistent/test.conf", &config, error));
    CHECK(std::string(error).find("cannot open") != std::string::npos);
}
