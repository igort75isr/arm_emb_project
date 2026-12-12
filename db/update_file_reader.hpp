/**
 * @file update_file_reader.hpp
 * @brief Reads new lines of the price update file.
 */
#ifndef PARKING_UPDATE_FILE_READER_HPP
#define PARKING_UPDATE_FILE_READER_HPP

#include <string>
#include <vector>

namespace parking {

/** Remembers how much of the file was read. */
class UpdateFileReader {
public:
    explicit UpdateFileReader(std::string path) : path_(std::move(path)) {}

    /**
     * @brief Reads the complete lines added since the last call.
     *
     * A last line without a newline is still being written, so it is left for the
     * next call. When the file became shorter it is read from its start.
     *
     * @return The lines without newlines; empty when the file does not exist.
     */
    std::vector<std::string> read_new_lines();

    /** Makes the next call read the whole file again. */
    void rewind() { offset_ = 0; }

private:
    std::string path_;
    long long offset_ = 0;
};

}  // namespace parking

#endif
