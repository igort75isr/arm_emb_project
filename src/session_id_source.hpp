/**
 * @file session_id_source.hpp
 * @brief Gives every parking session its own number.
 */
#ifndef PARKING_SESSION_ID_SOURCE_HPP
#define PARKING_SESSION_ID_SOURCE_HPP

#include <cstdint>
#include <string>

namespace parking {

/**
 * Session ids always increase, also after a server restart or when the clock is set
 * back. A file holds the first id that was never reserved. Ids are reserved in blocks
 * before they are used, so a crash can skip ids but never repeat them.
 */
class SessionIdSource {
public:
    /** Number of ids that are reserved at once. */
    static constexpr int64_t kBlockSize = int64_t{1} << 32;

    /**
     * @brief Reserves the first block.
     * @param path File with the next free id.
     * @param first_id First id when the file does not exist yet.
     * @throws std::runtime_error when the file is damaged or cannot be written.
     */
    SessionIdSource(std::string path, int64_t first_id);

    /** @return The id that the next call of take() returns. */
    int64_t peek() const { return next_; }

    /**
     * @return A new id.
     * @throws std::runtime_error when a new block cannot be reserved.
     */
    int64_t take();

private:
    void reserve_block();

    std::string path_;
    int64_t next_;
    int64_t limit_ = 0;
};

}  // namespace parking

#endif
