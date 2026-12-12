/**
 * @file session_id_source.cpp
 * @brief Implementation of the session id source.
 */
#include "session_id_source.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <utility>

#include "system_failure.hpp"
#include "unique_fd.hpp"

namespace parking {
namespace {

constexpr mode_t kFileMode = 0640;

int64_t read_next_id(const std::string &path, int64_t first_id)
{
    if (!std::filesystem::exists(path)) {
        return first_id;
    }
    std::ifstream file(path);
    int64_t id = 0;
    if (!(file >> id) || id <= 0 ||
        id > std::numeric_limits<int64_t>::max() - SessionIdSource::kBlockSize) {
        throw std::runtime_error("no valid session id in " + path);
    }
    return id;
}

/** Replaces the file, so that it is never half written, also after a power loss. */
void write_next_id(const std::string &path, int64_t id)
{
    const std::string temporary = path + ".tmp";
    {
        const UniqueFd fd(open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC,
                               kFileMode));
        if (!fd.valid() || dprintf(fd.get(), "%lld\n", static_cast<long long>(id)) < 0 ||
            fsync(fd.get()) == -1) {
            throw_errno("write " + temporary);
        }
    }
    if (std::rename(temporary.c_str(), path.c_str()) == -1) {
        throw_errno("write " + path);
    }
    const std::string directory = std::filesystem::path(path).parent_path();
    const UniqueFd fd(open(directory.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (!fd.valid() || fsync(fd.get()) == -1) {
        throw_errno("sync " + directory);
    }
}

}  // namespace

SessionIdSource::SessionIdSource(std::string path, int64_t first_id)
    : path_(std::move(path)), next_(read_next_id(path_, first_id))
{
    reserve_block();
}

int64_t SessionIdSource::take()
{
    if (next_ == limit_) {
        reserve_block();
    }
    return next_++;
}

void SessionIdSource::reserve_block()
{
    const int64_t limit = next_ + kBlockSize;
    write_next_id(path_, limit);
    limit_ = limit;
}

}  // namespace parking
