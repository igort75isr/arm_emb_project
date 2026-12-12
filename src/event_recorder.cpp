/**
 * @file event_recorder.cpp
 * @brief Implementation of the LOCAL_UT event records.
 */
#include "event_recorder.hpp"

#ifdef LOCAL_UT
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>
#endif

namespace parking {

#ifdef LOCAL_UT
namespace {

constexpr const char *kDefaultRecordFile = "build/local-ut/ut_records.jsonl";
constexpr int kCoordinateDecimals = 6;

bool append_record(const std::string &record)
{
    const char *path = std::getenv("LOCAL_UT_RECORD_FILE");
    std::ofstream file(path != nullptr && *path != '\0' ? path : kDefaultRecordFile,
                       std::ios::app);
    file << record << std::endl;
    return file.good();
}

}  // namespace

bool record_start(const std::string &client, double latitude, double longitude)
{
    std::ostringstream record;
    record << std::fixed << std::setprecision(kCoordinateDecimals)
           << R"({"event":"start","client":")" << client << R"(","latitude":)"
           << latitude << R"(,"longitude":)" << longitude << '}';
    return append_record(record.str());
}

bool record_end(const std::string &client, long duration_seconds)
{
    return append_record(R"({"event":"end","client":")" + client +
                         R"(","duration_sec":)" + std::to_string(duration_seconds) +
                         "}");
}

bool record_error(const std::string &client, const std::string &code)
{
    return append_record(R"({"event":"error","client":")" + client +
                         R"(","code":")" + code + R"("})");
}
#else
bool record_start(const std::string &, double, double) { return true; }
bool record_end(const std::string &, long) { return true; }
bool record_error(const std::string &, const std::string &) { return true; }
#endif

}  // namespace parking
