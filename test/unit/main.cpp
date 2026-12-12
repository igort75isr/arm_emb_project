/**
 * @file main.cpp
 * @brief Runs all registered unit tests.
 */
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>

#include "check.hpp"

namespace parking_test {
namespace {

struct Test {
    const char *name;
    void (*run)();
};

std::vector<Test> &tests()
{
    static std::vector<Test> list;
    return list;
}

}  // namespace

Registration::Registration(const char *name, void (*run)())
{
    tests().push_back({name, run});
}

TemporaryDirectory::TemporaryDirectory()
{
    std::string name =
        (std::filesystem::temp_directory_path() / "parking-unit-XXXXXX").string();
    if (mkdtemp(name.data()) == nullptr) {
        throw std::runtime_error("mkdtemp failed");
    }
    path_ = name;
}

TemporaryDirectory::~TemporaryDirectory()
{
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
}

std::string read_file(const std::string &path)
{
    std::ifstream file(path);
    std::ostringstream content;
    content << file.rdbuf();
    return content.str();
}

void write_file(const std::string &path, const std::string &content)
{
    std::ofstream file(path);
    file << content;
}

}  // namespace parking_test

int main()
{
    int failures = 0;
    for (const auto &test : parking_test::tests()) {
        try {
            test.run();
            std::cout << test.name << " ... ok" << std::endl;
        } catch (const std::exception &error) {
            failures++;
            std::cout << test.name << " ... FAIL " << error.what() << std::endl;
        }
    }
    std::cout << "Ran " << parking_test::tests().size() << " unit tests, " << failures
              << " failed" << std::endl;
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
