/**
 * @file request_parser.hpp
 * @brief Parses one line of the TCP protocol.
 */
#ifndef PARKING_REQUEST_PARSER_HPP
#define PARKING_REQUEST_PARSER_HPP

#include <string>

namespace parking {

enum class RequestType { Start, End, InvalidStart, InvalidEnd, Unknown };

/** A parsed request. The coordinates are set only for RequestType::Start. */
struct Request {
    RequestType type = RequestType::Unknown;
    double latitude = 0.0;
    double longitude = 0.0;
};

/**
 * @brief Parses a request line without its newline.
 *
 * Accepted lines are `START <latitude> <longitude>` (whitespace, one comma, or
 * both separate the coordinates) and `END`. Commands are not case sensitive.
 *
 * @param line Text received from the client.
 * @return The request, or one of the invalid types.
 */
Request parse_request(const std::string &line);

}  // namespace parking

#endif
