/**
 * @file arguments.h
 * @brief Command-line arguments of the price updater.
 */
#ifndef PARKING_ARGUMENTS_H
#define PARKING_ARGUMENTS_H

#include <stdbool.h>

#include "price_update.h"

#define ARGUMENT_ERROR_SIZE 256

typedef enum { COMMAND_CHANGE, COMMAND_LIST, COMMAND_CUSTOMERS, COMMAND_HELP } Command;

/** Parsed command line. */
typedef struct {
    Command command;
    const char *config_path; /**< NULL for the default CONFIG file. */
    PriceUpdate update;      /**< Only for COMMAND_CHANGE. */
} Arguments;

/** Help text. */
extern const char *const USAGE;

/**
 * @brief Parses and checks the command line.
 * @param error Reason when the result is false.
 * @return false when the arguments are wrong.
 */
bool parse_arguments(int argc, char **argv, Arguments *arguments,
                     char error[ARGUMENT_ERROR_SIZE]);

#endif
