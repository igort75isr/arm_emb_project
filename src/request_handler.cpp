/**
 * @file request_handler.cpp
 * @brief Implementation of the START and END operations.
 */
#include "request_handler.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <iomanip>
#include <sstream>
#include <utility>

#include "event_recorder.hpp"
#include "logger.h"
#include "pricing.hpp"
#include "utc_time.h"

namespace parking {
namespace {

constexpr size_t kMaxSessions = 10000;
constexpr int kCoordinateDecimals = 6;
constexpr int64_t kSessionIdsPerMs = 1000;

template <size_t Size>
void copy_text(char (&target)[Size], const std::string &text)
{
    (void)std::snprintf(target, Size, "%s", text.c_str());
}

}  // namespace

RequestHandler::RequestHandler(SharedMemory &memory, std::string currency)
    : memory_(memory), currency_(std::move(currency)), sessions_(kMaxSessions),
      last_session_id_(parking_now_ms() * kSessionIdsPerMs)
{
    memory_.set_server_start_id(last_session_id_);
}

/** Uses the clock, so that ids stay unique after a server restart. */
int64_t RequestHandler::next_session_id()
{
    last_session_id_ =
        std::max(last_session_id_ + 1, parking_now_ms() * kSessionIdsPerMs);
    return last_session_id_;
}

std::optional<ParkingLot> RequestHandler::lot_at(double latitude, double longitude) const
{
    std::optional<ParkingLot> result;
    memory_.with_lots([&](const ParkingLot *lots, size_t count) {
        const ParkingLot *lot = find_lot(lots, count, latitude, longitude);
        if (lot != nullptr) {
            result = *lot;
        }
    });
    return result;
}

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
    const std::optional<ParkingLot> lot = lot_at(request.latitude, request.longitude);
    if (!lot) {
        return reject(client, "NO_PARKING_LOT");
    }

    ParkingSession session{};
    ParkingEvent &event = session.start;
    event.type = EventType::Start;
    event.session_id = next_session_id();
    copy_text(event.customer_id, client);
    event.latitude = request.latitude;
    event.longitude = request.longitude;
    copy_text(event.city, lot->city);
    copy_text(event.lot_name, lot->name);
    event.price_per_minute = lot->price_per_minute;
    event.started_at_ms = parking_now_ms();
    session.started_at = std::chrono::steady_clock::now();
    if (!memory_.push(event)) {
        return reject(client, "DATABASE_BUSY");
    }
    sessions_.add(client, session);

    std::ostringstream position;
    position << std::fixed << std::setprecision(kCoordinateDecimals)
             << "lat=" << request.latitude << " lon=" << request.longitude;
    parking_log(PARKING_LOG_INFO, "parking started client=%s %s city=\"%s\" lot=\"%s\"",
                client.c_str(), position.str().c_str(), lot->city, lot->name);
    if (!record_start(client, request.latitude, request.longitude)) {
        return std::nullopt;
    }
    return "OK PARKING_STARTED " + position.str() + "\n";
}

std::optional<std::string> RequestHandler::end(const std::string &client)
{
    const ParkingSession *session = sessions_.find(client);
    if (session == nullptr) {
        return reject(client, "NO_ACTIVE_PARKING");
    }
    ParkingEvent event = session->start;
    event.type = EventType::End;
    event.duration_sec = std::chrono::duration_cast<std::chrono::seconds>(
                             std::chrono::steady_clock::now() - session->started_at)
                             .count();
    event.ended_at_ms = parking_now_ms();
    event.fee = calculate_fee(event.duration_sec, event.price_per_minute);
    if (!memory_.push(event)) {
        return reject(client, "DATABASE_BUSY");
    }
    sessions_.remove(client);

    std::array<char, PRICE_TEXT_SIZE> fee{};
    parking_format_price(event.fee, fee.data());
    const std::string result = "duration_sec=" + std::to_string(event.duration_sec) +
                               " price=" + fee.data() + " currency=" + currency_;
    parking_log(PARKING_LOG_INFO, "parking ended client=%s %s", client.c_str(),
                result.c_str());
    if (!record_end(client, event.duration_sec)) {
        return std::nullopt;
    }
    return "OK PARKING_ENDED " + result + "\n";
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
