#include "check.hpp"
#include "price_file.hpp"
#include "price_update.h"
#include "update_file_reader.hpp"

using parking::UpdateFileReader;
using parking_test::read_file;
using parking_test::TemporaryDirectory;
using parking_test::write_file;

namespace {

constexpr const char *kAddLine =
    "1,2026-12-12T18:47:26.120Z,add,Tel Aviv,Dizengoff,32.0779,34.7741,150,0.25";

}  // namespace

TEST(update_line_with_all_fields)
{
    PriceUpdate update;
    CHECK(price_update_parse(kAddLine, &update));
    CHECK(update.seq == 1);
    CHECK(update.operation == PRICE_ADD);
    CHECK(std::string(update.lot.city) == "Tel Aviv");
    CHECK(std::string(update.lot.name) == "Dizengoff");
    CHECK(update.lot.center_lat == 32.0779 && update.lot.center_lon == 34.7741);
    CHECK(update.lot.radius_m == 150 && update.lot.price_per_minute == 25);
}

TEST(update_line_with_empty_fields)
{
    PriceUpdate update;
    CHECK(price_update_parse("2,t,update,Tel Aviv,Dizengoff,,,,0.30", &update));
    CHECK(update.given.price && !update.given.position && !update.given.radius);
    CHECK(update.lot.price_per_minute == 30);
    CHECK(price_update_parse("3,t,remove,Tel Aviv,Dizengoff,,,,", &update));
    CHECK(update.operation == PRICE_REMOVE);
}

TEST(broken_update_lines_are_refused)
{
    PriceUpdate update;
    for (const char *line :
         {"", "hello", "1,t,add,City,Lot,32,34,150", "1,t,add,City,Lot,32,34,150,1,x",
          "0,t,remove,City,Lot,,,,", "x,t,remove,City,Lot,,,,", "1,t,drop,City,Lot,,,,",
          "1,t,add,City,Lot,,,150,1", "1,t,add,City,Lot,32,,150,1",
          "1,t,update,City,Lot,,,,", "1,t,update,City,Lot,99,34,,",
          "1,t,update,City,Lot,,,-5,", "1,t,update,City,Lot,,,,cheap",
          "1,t,remove,City,,,,,", "1,t,remove,City,Lot,,,,5"}) {
        CHECK(!price_update_parse(line, &update));
    }
}

TEST(appended_updates_are_numbered_and_readable)
{
    TemporaryDirectory directory;
    const std::string path = directory.file("updates.csv");
    PriceUpdate update;
    CHECK(price_update_parse(kAddLine, &update));
    CHECK(price_update_append(path.c_str(), 0, &update) && update.seq == 1);
    CHECK(price_update_append(path.c_str(), 0, &update) && update.seq == 2);
    CHECK(price_update_append(path.c_str(), 10, &update) && update.seq == 11);

    const auto lines = UpdateFileReader(path).read_new_lines();
    CHECK(lines.size() == 3);
    PriceUpdate parsed;
    CHECK(price_update_parse(lines[2].c_str(), &parsed) && parsed.seq == 11);
    CHECK(parsed.lot.center_lat == 32.0779 && parsed.lot.price_per_minute == 25);
}

TEST(append_after_a_partial_line_starts_a_new_line)
{
    TemporaryDirectory directory;
    const std::string path = directory.file("updates.csv");
    write_file(path, "1,t,remove,City,Lot,,,,\n2,t,rem");
    PriceUpdate update;
    CHECK(price_update_parse(kAddLine, &update));
    CHECK(price_update_append(path.c_str(), 0, &update) && update.seq == 3);
    CHECK(read_file(path).find("2,t,rem\n3,") != std::string::npos);
}

TEST(reader_returns_only_new_complete_lines)
{
    TemporaryDirectory directory;
    const std::string path = directory.file("updates.csv");
    UpdateFileReader reader(path);
    CHECK(reader.read_new_lines().empty());
    write_file(path, "one\ntwo\npart");
    CHECK(reader.read_new_lines() == (std::vector<std::string>{"one", "two"}));
    CHECK(reader.read_new_lines().empty());
    write_file(path, "one\ntwo\npartial\n");
    CHECK(reader.read_new_lines() == std::vector<std::string>{"partial"});
    write_file(path, "new\n");
    CHECK(reader.read_new_lines() == std::vector<std::string>{"new"});
    reader.rewind();
    CHECK(reader.read_new_lines() == std::vector<std::string>{"new"});
}

TEST(price_file_round_trip)
{
    TemporaryDirectory directory;
    const std::string path = directory.file("prices.csv");
    CHECK(parking::load_price_file(path).empty());
    PriceUpdate update;
    CHECK(price_update_parse(kAddLine, &update));
    parking::save_price_file(path, {update.lot});
    const auto lots = parking::load_price_file(path);
    CHECK(lots.size() == 1);
    CHECK(std::string(lots[0].name) == "Dizengoff");
    CHECK(lots[0].center_lon == 34.7741 && lots[0].price_per_minute == 25);

    write_file(path, "broken\nCity,Lot,1,2,3,0.10\nCity,Lot2,1,2,,0.10\n");
    CHECK(parking::load_price_file(path).size() == 1);
}
