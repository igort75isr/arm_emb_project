/**
 * @file update_file_reader.cpp
 * @brief Implementation of the update file reader.
 */
#include "update_file_reader.hpp"

#include <fstream>

namespace parking {

std::vector<std::string> UpdateFileReader::read_new_lines()
{
    std::vector<std::string> lines;
    std::ifstream file(path_, std::ios::ate);
    if (!file) {
        return lines;
    }
    if (file.tellg() < offset_) {
        offset_ = 0;
    }
    file.seekg(offset_);
    std::string line;
    while (std::getline(file, line) && !file.eof()) {
        offset_ = file.tellg();
        lines.push_back(line);
    }
    return lines;
}

}  // namespace parking
