#include "check.hpp"
#include "parking_lot.h"

TEST(price_text_is_exact)
{
    int64_t price = 0;
    CHECK(parking_parse_price("0.25", &price) && price == 25);
    CHECK(parking_parse_price("0.3", &price) && price == 30);
    CHECK(parking_parse_price("12", &price) && price == 1200);
    CHECK(parking_parse_price("0", &price) && price == 0);
    CHECK(parking_parse_price("9999999.99", &price) && price == 999999999);
    for (const char *bad : {"", "-1", "+1", ".5", "1.", "0.255", "1e3", "1,5", "abc",
                            "0.2x", " 1", "10000000"}) {
        CHECK(!parking_parse_price(bad, &price));
    }
    char text[PRICE_TEXT_SIZE];
    parking_format_price(1205, text);
    CHECK(std::string(text) == "12.05");
}

TEST(names_cannot_break_the_file_format)
{
    char name[LOT_NAME_SIZE];
    CHECK(parking_lot_set_name(name, "Tel Aviv"));
    CHECK(parking_lot_set_name(name, "תל אביב"));
    CHECK(parking_lot_set_name(name, std::string(LOT_NAME_SIZE - 1, 'x').c_str()));
    CHECK(!parking_lot_set_name(name, std::string(LOT_NAME_SIZE, 'x').c_str()));
    for (const char *bad : {"", "a,b", "a\nb", "a\"b"}) {
        CHECK(!parking_lot_set_name(name, bad));
    }
}

TEST(position_and_radius_ranges)
{
    double value = 0;
    CHECK(parking_parse_latitude("-90", &value) && parking_parse_longitude("180", &value));
    CHECK(!parking_parse_latitude("90.1", &value));
    CHECK(!parking_parse_longitude("-180.1", &value));
    CHECK(!parking_parse_latitude("nan", &value));
    CHECK(parking_parse_radius("0.5", &value));
    CHECK(!parking_parse_radius("0", &value));
    CHECK(!parking_parse_radius("-5", &value));
    CHECK(!parking_parse_radius("inf", &value));
}
