#include "check.hpp"
#include "request_parser.hpp"

using parking::parse_request;
using parking::Request;
using parking::RequestType;

TEST(start_accepts_spaces_or_one_comma_between_coordinates)
{
    for (const char *line : {"START 1.5 -2", "start 1.5,-2", "START 1.5 , -2", "START\t1.5\t-2",
                             "  START 1.5 -2\r"}) {
        const Request request = parse_request(line);
        CHECK(request.type == RequestType::Start);
        CHECK(request.latitude == 1.5 && request.longitude == -2);
    }
}

TEST(start_refuses_malformed_coordinates)
{
    for (const char *line : {"START", "START 1", "START 1-2", "START 1+2", "START 1.5.5",
                             "START 1,,2", "START 1 , , 2", "START ,1 2", "START 1 2,",
                             "START 1 2 3", "START 1 2x", "START 91 0", "START 0 181",
                             "START nan 0", "START 0 inf"}) {
        CHECK(parse_request(line).type == RequestType::InvalidStart);
    }
}

TEST(end_takes_no_arguments)
{
    CHECK(parse_request("END").type == RequestType::End);
    CHECK(parse_request("END 1").type == RequestType::InvalidEnd);
    CHECK(parse_request("ENDING").type == RequestType::Unknown);
    CHECK(parse_request("").type == RequestType::Unknown);
}
