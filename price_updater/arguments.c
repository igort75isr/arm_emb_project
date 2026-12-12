/**
 * @file arguments.c
 * @brief Implementation of the command-line parser.
 */
#define _GNU_SOURCE

#include "arguments.h"

#include <getopt.h>
#include <stdio.h>
#include <string.h>

const char *const USAGE =
    "Usage: parking-price-updater [-c config-file] <command> [options]\n"
    "\n"
    "Commands:\n"
    "  add        Add a parking lot; needs all options\n"
    "  update     Change a parking lot; only the given values change\n"
    "  remove     Remove a parking lot; needs --city and --lot\n"
    "  list       Show all parking lots and prices\n"
    "  customers  Show the customer parking records\n"
    "\n"
    "Options:\n"
    "  --city NAME      City\n"
    "  --lot NAME       Parking lot in the city\n"
    "  --lat DEGREES    Latitude of the center, with --lon\n"
    "  --lon DEGREES    Longitude of the center, with --lat\n"
    "  --radius METERS  Radius of the parking zone\n"
    "  --price AMOUNT   Price per minute, such as 0.25\n"
    "\n"
    "Exit codes: 0 done, 1 rejected, 2 wrong arguments, 3 saved but not applied yet,\n"
    "            4 operation failed\n";

enum {
    OPTION_CITY = 'C',
    OPTION_LOT = 'L',
    OPTION_LATITUDE = 'a',
    OPTION_LONGITUDE = 'o',
    OPTION_RADIUS = 'r',
    OPTION_PRICE = 'p',
    OPTION_CONFIG = 'c',
    OPTION_HELP = 'h'
};

static const struct option OPTIONS[] = {
    {"city", required_argument, NULL, OPTION_CITY},
    {"lot", required_argument, NULL, OPTION_LOT},
    {"lat", required_argument, NULL, OPTION_LATITUDE},
    {"lon", required_argument, NULL, OPTION_LONGITUDE},
    {"radius", required_argument, NULL, OPTION_RADIUS},
    {"price", required_argument, NULL, OPTION_PRICE},
    {"config", required_argument, NULL, OPTION_CONFIG},
    {"help", no_argument, NULL, OPTION_HELP},
    {NULL, 0, NULL, 0},
};

/** Which options were given. */
typedef struct {
    bool city;
    bool lot;
    bool latitude;
    bool longitude;
    bool any;
} GivenOptions;

/** Stores the value of a parking lot option. Returns false when it is not valid. */
static bool set_lot_value(int option, PriceUpdate *update, GivenOptions *given)
{
    ParkingLot *lot = &update->lot;
    given->any = true;
    switch (option) {
    case OPTION_CITY:
        given->city = true;
        return parking_lot_set_name(lot->city, optarg);
    case OPTION_LOT:
        given->lot = true;
        return parking_lot_set_name(lot->name, optarg);
    case OPTION_LATITUDE:
        given->latitude = true;
        return parking_parse_latitude(optarg, &lot->center_lat);
    case OPTION_LONGITUDE:
        given->longitude = true;
        return parking_parse_longitude(optarg, &lot->center_lon);
    case OPTION_RADIUS:
        update->given.radius = true;
        return parking_parse_radius(optarg, &lot->radius_m);
    case OPTION_PRICE:
        update->given.price = true;
        return parking_parse_price(optarg, &lot->price_per_minute);
    default:
        return false;
    }
}

static bool fail(char error[ARGUMENT_ERROR_SIZE], const char *message)
{
    (void)snprintf(error, ARGUMENT_ERROR_SIZE, "%s", message);
    return false;
}

static bool check_change(const char *command, Arguments *arguments,
                         const GivenOptions *given, char error[ARGUMENT_ERROR_SIZE])
{
    PriceUpdate *update = &arguments->update;
    if (!price_operation_parse(command, &update->operation)) {
        (void)snprintf(error, ARGUMENT_ERROR_SIZE, "unknown command '%.64s'", command);
        return false;
    }
    if (!given->city || !given->lot) {
        return fail(error, "--city and --lot are required");
    }
    if (given->latitude != given->longitude) {
        return fail(error, "--lat and --lon must be given together");
    }
    update->given.position = given->latitude;
    if (price_update_complete(update)) {
        return true;
    }
    switch (update->operation) {
    case PRICE_ADD:
        return fail(error, "add needs --lat, --lon, --radius and --price");
    case PRICE_UPDATE:
        return fail(error, "update needs at least one value to change");
    case PRICE_REMOVE:
        break;
    }
    return fail(error, "remove takes only --city and --lot");
}

bool parse_arguments(int argc, char **argv, Arguments *arguments,
                     char error[ARGUMENT_ERROR_SIZE])
{
    GivenOptions given = {false, false, false, false, false};
    memset(arguments, 0, sizeof(*arguments));

    int option;
    int index = 0;
    while ((option = getopt_long(argc, argv, "c:h", OPTIONS, &index)) != -1) {
        if (option == OPTION_HELP) {
            arguments->command = COMMAND_HELP;
            return true;
        }
        if (option == '?') {
            return fail(error, "unknown option or missing value");
        }
        if (option == OPTION_CONFIG) {
            arguments->config_path = optarg;
        } else if (!set_lot_value(option, &arguments->update, &given)) {
            (void)snprintf(error, ARGUMENT_ERROR_SIZE, "invalid value for --%s: '%.64s'",
                           OPTIONS[index].name, optarg);
            return false;
        }
    }
    if (optind != argc - 1) {
        return fail(error, "exactly one command is required");
    }

    const char *command = argv[optind];
    bool is_list = strcmp(command, "list") == 0;
    if (is_list || strcmp(command, "customers") == 0) {
        arguments->command = is_list ? COMMAND_LIST : COMMAND_CUSTOMERS;
        return !given.any || fail(error, "this command takes no options");
    }
    arguments->command = COMMAND_CHANGE;
    return check_change(command, arguments, &given, error);
}
