/**
 * @file request_handler.cpp
 * @brief Implementation of the START and END operations.
 */
#include "request_handler.hpp"

#include <iomanip>
#include <sstream>

#include "event_recorder.hpp"
#include "logger.h"

namespace parking {
namespace {

constexpr size_t kMaxSessions = 10000;
constexpr int kCoordinateDecimals = 6;

}  // namespace

RequestHandler::RequestHandler() : sessions_(kMaxSessions) {}

std::optional<std::string> RequestHandler::handle(const std::string &client,
                                                  const std::string &line)
{
    const Request request = parse_request(line);
    switch (request.type) {
    case RequestType::Start:
        return start(client, request);
    case RequestType::End:
        return end(client);
    case RequestType::InvalidStart:
        return reject(client, "INVALID_START",
                      "Expected: START <latitude> <longitude>");
    case RequestType::InvalidEnd:
        return reject(client, "INVALID_END", "Expected: END");
    case RequestType::Unknown:
        break;
    }
    return reject(client, "UNKNOWN_COMMAND", "Use START <latitude> <longitude> or END");
}

std::optional<std::string> RequestHandler::reject_too_long(const std::string &client)
{
    return reject(client, "REQUEST_TOO_LONG");
}

std::optional<std::string> RequestHandler::start(const std::string &client,
                                                 const Request &request)
{
    if (sessions_.find(client) != nullptr) {
        return reject(client, "PARKING_ALREADY_STARTED");
    }
    if (sessions_.full()) {
        return reject(client, "SERVER_SESSION_CAPACITY");
    }
    if (!record_start(client, request.latitude, request.longitude)) {
        return std::nullopt;
    }
    sessions_.add(client, {request.latitude, request.longitude,
                           std::chrono::steady_clock::now()});

    std::ostringstream position;
    position << std::fixed << std::setprecision(kCoordinateDecimals)
             << "lat=" << request.latitude << " lon=" << request.longitude;
    parking_log(PARKING_LOG_INFO, "parking started client=%s %s", client.c_str(),
                position.str().c_str());
    return "OK PARKING_STARTED " + position.str() + "\n";
}

std::optional<std::string> RequestHandler::end(const std::string &client)
{
    const ParkingSession *session = sessions_.find(client);
    if (session == nullptr) {
        return reject(client, "NO_ACTIVE_PARKING");
    }
    const long duration = std::chrono::duration_cast<std::chrono::seconds>(
                              std::chrono::steady_clock::now() - session->started_at)
                              .count();
    if (!record_end(client, duration)) {
        return std::nullopt;
    }
    sessions_.remove(client);

    parking_log(PARKING_LOG_INFO, "parking ended client=%s duration_sec=%ld",
                client.c_str(), duration);
    return "OK PARKING_ENDED duration_sec=" + std::to_string(duration) +
           " price=UNCONFIGURED currency=UNSET\n";
}

std::optional<std::string> RequestHandler::reject(const std::string &client,
                                                  const std::string &code,
                                                  const std::string &hint)
{
    parking_log(PARKING_LOG_WARNING, "request rejected client=%s code=%s", client.c_str(),
                code.c_str());
    if (!record_error(client, code)) {
        return std::nullopt;
    }
    return "ERROR " + code + (hint.empty() ? "" : " " + hint) + "\n";
}

}  // namespace parking
