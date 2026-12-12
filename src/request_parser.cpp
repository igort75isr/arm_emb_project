/**
 * @file request_parser.cpp
 * @brief Implementation of the request line parser.
 */
#include "request_parser.hpp"

#include <strings.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>

namespace parking {
namespace {

constexpr double kMaxLatitude = 90.0;
constexpr double kMaxLongitude = 180.0;
constexpr const char *kWhitespace = " \t\n\v\f\r";

std::string trim(const std::string &text)
{
    const size_t first = text.find_first_not_of(kWhitespace);
    if (first == std::string::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(kWhitespace) - first + 1);
}

/** Reads one finite number at @p offset and moves the offset behind it. */
bool parse_number(const std::string &text, size_t &offset, double &value)
{
    const char *begin = text.c_str() + offset;
    char *end = nullptr;
    errno = 0;
    value = std::strtod(begin, &end);
    if (end == begin || errno == ERANGE || !std::isfinite(value)) {
        return false;
    }
    offset += static_cast<size_t>(end - begin);
    return true;
}

/** Moves the offset behind whitespace, one comma, or both. */
bool skip_separator(const std::string &text, size_t &offset)
{
    const size_t begin = offset;
    offset = std::min(text.find_first_not_of(kWhitespace, offset), text.size());
    if (offset < text.size() && text[offset] == ',') {
        offset++;
    }
    return offset > begin;  // strtod() skips whitespace after the comma.
}

bool parse_coordinates(const std::string &text, Request &request)
{
    size_t offset = 0;
    if (!parse_number(text, offset, request.latitude) ||
        !skip_separator(text, offset) ||
        !parse_number(text, offset, request.longitude)) {
        return false;
    }
    return offset == text.size() &&
           std::fabs(request.latitude) <= kMaxLatitude &&
           std::fabs(request.longitude) <= kMaxLongitude;
}

}  // namespace

Request parse_request(const std::string &line)
{
    const std::string text = trim(line);
    const size_t command_end = text.find_first_of(kWhitespace);
    const std::string command = text.substr(0, command_end);
    const std::string arguments =
        command_end == std::string::npos ? "" : trim(text.substr(command_end));

    Request request;
    if (strcasecmp(command.c_str(), "START") == 0) {
        request.type = parse_coordinates(arguments, request)
                           ? RequestType::Start
                           : RequestType::InvalidStart;
    } else if (strcasecmp(command.c_str(), "END") == 0) {
        request.type = arguments.empty() ? RequestType::End : RequestType::InvalidEnd;
    }
    return request;
}

}  // namespace parking
