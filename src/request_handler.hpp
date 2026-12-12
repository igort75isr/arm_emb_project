/**
 * @file request_handler.hpp
 * @brief Applies protocol requests to the parking sessions.
 */
#ifndef PARKING_REQUEST_HANDLER_HPP
#define PARKING_REQUEST_HANDLER_HPP

#include <optional>
#include <string>

#include "request_parser.hpp"
#include "session_id_source.hpp"
#include "session_table.hpp"
#include "shared_memory.hpp"

namespace parking {

/** Turns each request line into a reply. It does not know about sockets. */
class RequestHandler {
public:
    /**
     * @param memory Source of the parking lots and receiver of the parking events;
     *        must outlive the handler.
     * @param session_ids Source of the session ids; must outlive the handler.
     * @param currency Currency name shown in replies.
     */
    RequestHandler(SharedMemory &memory, SessionIdSource &session_ids,
                   std::string currency);

    /**
     * @brief Handles one request line.
     * @param client Customer identifier (the client's IPv4 address).
     * @param line Request without its newline.
     * @return The reply, or no value when the connection must be closed.
     */
    std::optional<std::string> handle(const std::string &client, const std::string &line);

    /** @return The reply for a request that does not fit in the input buffer. */
    std::optional<std::string> reject_too_long(const std::string &client);

private:
    std::optional<std::string> start(const std::string &client, const Request &request);
    std::optional<std::string> end(const std::string &client);
    std::optional<std::string> reject(const std::string &client, const std::string &code,
                                      const std::string &hint = "");

    std::optional<ParkingLot> lot_at(double latitude, double longitude) const;

    SharedMemory &memory_;
    SessionIdSource &session_ids_;
    std::string currency_;
    SessionTable sessions_;
};

}  // namespace parking

#endif
