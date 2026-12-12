/**
 * @file main.c
 * @brief Price updater: changes parking lots and prices from the command line.
 *
 * A change is written to the price update file. SIGHUP then tells the database
 * process to apply it, and the updater waits for the result.
 */
#define _DEFAULT_SOURCE

#include <errno.h>
#include <inttypes.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

#include "arguments.h"
#include "config.h"
#include "database_view.h"
#include "logger.h"
#include "pid_file.h"
#include "price_update.h"

typedef enum {
    EXIT_DONE = 0,
    EXIT_REJECTED = 1,
    EXIT_WRONG_ARGUMENTS = 2,
    EXIT_NOT_APPLIED_YET = 3,
    EXIT_FAILED = 4
} ExitCode;

/** Tells the database process to read the update file. */
static bool signal_database(const char *pid_file)
{
    pid_t database = pid_file_owner(pid_file);
    return database > 0 && kill(database, SIGHUP) == 0;
}

static ExitCode report(const PriceUpdate *update, UpdateOutcome outcome,
                       const char *reason)
{
    const char *operation = price_operation_name(update->operation);
    const ParkingLot *lot = &update->lot;
    switch (outcome) {
    case RESULT_APPLIED:
        parking_log(PARKING_LOG_INFO,
                    "applied seq=%" PRId64 " operation=%s city=\"%s\" lot=\"%s\"",
                    update->seq, operation, lot->city, lot->name);
        (void)printf("Applied: %s %s, %s\n", operation, lot->city, lot->name);
        return EXIT_DONE;
    case RESULT_REJECTED:
        parking_log(PARKING_LOG_WARNING,
                    "rejected seq=%" PRId64
                    " operation=%s city=\"%s\" lot=\"%s\" reason=%s",
                    update->seq, operation, lot->city, lot->name, reason);
        (void)fprintf(stderr, "Rejected: %s\n", reason);
        return EXIT_REJECTED;
    case RESULT_WAITING:
        break;
    }
    parking_log(PARKING_LOG_WARNING,
                "saved but not applied yet seq=%" PRId64
                " operation=%s city=\"%s\" lot=\"%s\"",
                update->seq, operation, lot->city, lot->name);
    (void)fprintf(stderr, "Saved, but the database did not apply it yet. A stopped "
                          "database applies it at its next start.\n");
    return EXIT_NOT_APPLIED_YET;
}

static ExitCode change_prices(const ParkingConfig *config, PriceUpdate *update)
{
    int64_t last_seq;
    if (!view_last_update(config->db_file, &last_seq)) {
        (void)fprintf(stderr, "The database cannot be read; see the log.\n");
        return EXIT_FAILED;
    }
    if (!price_update_append(config->update_file, last_seq, update)) {
        parking_log(PARKING_LOG_ERROR, "cannot write %s: %s", config->update_file,
                    strerror(errno));
        (void)fprintf(stderr, "The price update file cannot be written; see the log.\n");
        return EXIT_FAILED;
    }

    char reason[REASON_SIZE] = "";
    UpdateOutcome outcome = RESULT_WAITING;
    if (signal_database(config->pid_file)) {
        outcome = view_wait_for_update(config->db_file, update->seq,
                                       config->updater_timeout_ms, reason);
    }
    return report(update, outcome, reason);
}

static ExitCode run(const ParkingConfig *config, Arguments *arguments)
{
    bool printed = false;
    switch (arguments->command) {
    case COMMAND_CHANGE:
        return change_prices(config, &arguments->update);
    case COMMAND_LIST:
        printed = view_print_lots(config->db_file);
        break;
    case COMMAND_CUSTOMERS:
        printed = view_print_customers(config->db_file);
        break;
    case COMMAND_HELP:
        break;
    }
    if (!printed) {
        (void)fprintf(stderr, "The database cannot be read; see the log.\n");
        return EXIT_FAILED;
    }
    return EXIT_DONE;
}

int main(int argc, char **argv)
{
    Arguments arguments;
    char argument_error[ARGUMENT_ERROR_SIZE];
    if (!parse_arguments(argc, argv, &arguments, argument_error)) {
        (void)fprintf(stderr, "%s\n\n%s", argument_error, USAGE);
        return EXIT_WRONG_ARGUMENTS;
    }
    if (arguments.command == COMMAND_HELP) {
        (void)fputs(USAGE, stdout);
        return EXIT_DONE;
    }

    ParkingConfig config;
    char config_error[CONFIG_ERROR_SIZE];
    if (!parking_config_load(arguments.config_path, &config, config_error)) {
        (void)fprintf(stderr, "%s\n", config_error);
        return EXIT_FAILED;
    }
    if (!parking_log_open("parking-price-updater", config.log_level, config.log_dir,
                          config.log_to_journal)) {
        perror("open log file");
        return EXIT_FAILED;
    }
    ExitCode exit_code = run(&config, &arguments);
    parking_log_close();
    return exit_code;
}
