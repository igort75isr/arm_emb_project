/**
 * @file check.hpp
 * @brief Minimal unit test support: tests register themselves and use CHECK.
 */
#ifndef PARKING_TEST_CHECK_HPP
#define PARKING_TEST_CHECK_HPP

#include <filesystem>
#include <stdexcept>
#include <string>

namespace parking_test {

/** Adds a test to the list that main() runs. */
struct Registration {
    Registration(const char *name, void (*run)());
};

/** A temporary folder that is removed at the end of the test. */
class TemporaryDirectory {
public:
    TemporaryDirectory();
    ~TemporaryDirectory();
    TemporaryDirectory(const TemporaryDirectory &) = delete;
    TemporaryDirectory &operator=(const TemporaryDirectory &) = delete;
    std::string file(const std::string &name) const { return path_ / name; }
    std::string path() const { return path_; }

private:
    std::filesystem::path path_;
};

std::string read_file(const std::string &path);
void write_file(const std::string &path, const std::string &content);

}  // namespace parking_test

/** Defines and registers a test. */
#define TEST(name)                                                       \
    static void name();                                                  \
    static const parking_test::Registration name##_registration(#name, name); \
    static void name()

/** Fails the current test when the condition is false. */
#define CHECK(condition)                                                          \
    do {                                                                          \
        if (!(condition)) {                                                       \
            throw std::runtime_error(std::string(__FILE__) + ":" +                \
                                     std::to_string(__LINE__) + ": " #condition); \
        }                                                                         \
    } while (false)

#endif
