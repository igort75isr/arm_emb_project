/**
 * @file config.c
 * @brief Implementation of the CONFIG file loader.
 */
#define _DEFAULT_SOURCE

#include "config.h"

#include <ctype.h>
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#ifndef PARKING_DEFAULT_CONFIG
#error "PARKING_DEFAULT_CONFIG must be defined by the Makefile"
#endif

#define DECIMAL 10
#define MAX_PORT 65535
#define MAX_SHM_SIZE (256 * 1024 * 1024)
#define MAX_LOTS 100000
#define MAX_INTERVAL_MS 600000
#define DIRECTORY_MODE 0750
#define MAX_CONFIG_LINE (PATH_MAX + 64)

static const ParkingConfig DEFAULTS = {
    .port = 5000,
    .shm_name = "/parking_shm",
    .shm_size_bytes = 1048576,
    .max_lots = 256,
    .currency = "ILS",
    .db_sync_interval_ms = 500,
    .updater_timeout_ms = 3000,
    .shutdown_timeout_ms = 2000,
    .log_level = PARKING_LOG_INFO,
    .log_to_journal = true,
    .data_dir = "../var",
    .log_dir = "../var/log",
};

/** Whole-number keys: where they are stored and their allowed range. */
static const struct {
    const char *key;
    size_t offset;
    int minimum;
    int maximum;
} INT_KEYS[] = {
    {"port", offsetof(ParkingConfig, port), 1, MAX_PORT},
    {"shm_size_bytes", offsetof(ParkingConfig, shm_size_bytes), 1, MAX_SHM_SIZE},
    {"max_lots", offsetof(ParkingConfig, max_lots), 1, MAX_LOTS},
    {"db_sync_interval_ms", offsetof(ParkingConfig, db_sync_interval_ms), 1,
     MAX_INTERVAL_MS},
    {"updater_timeout_ms", offsetof(ParkingConfig, updater_timeout_ms), 0,
     MAX_INTERVAL_MS},
    {"shutdown_timeout_ms", offsetof(ParkingConfig, shutdown_timeout_ms), 0,
     MAX_INTERVAL_MS},
};

/** Text keys: where they are stored and the size of that field. */
static const struct {
    const char *key;
    size_t offset;
    size_t size;
} TEXT_KEYS[] = {
    {"shm_name", offsetof(ParkingConfig, shm_name), CONFIG_NAME_SIZE},
    {"currency", offsetof(ParkingConfig, currency), CONFIG_CURRENCY_SIZE},
    {"data_dir", offsetof(ParkingConfig, data_dir), PATH_MAX},
    {"log_dir", offsetof(ParkingConfig, log_dir), PATH_MAX},
};

#define COUNT(array) (sizeof(array) / sizeof((array)[0]))

bool parking_parse_int(const char *text, int minimum, int maximum, int *value)
{
    char *end = NULL;
    errno = 0;
    long number = strtol(text, &end, DECIMAL);
    if (errno != 0 || end == text || *end != '\0' || number < minimum ||
        number > maximum) {
        return false;
    }
    *value = (int)number;
    return true;
}

static char *trim(char *text)
{
    while (isspace((unsigned char)*text)) {
        text++;
    }
    size_t length = strlen(text);
    while (length > 0 && isspace((unsigned char)text[length - 1])) {
        text[--length] = '\0';
    }
    return text;
}

static bool copy_text(char *target, size_t size, const char *text)
{
    int length = snprintf(target, size, "%s", text);
    return length > 0 && (size_t)length < size;
}

/** Stores one setting. Returns false for an unknown key or a bad value. */
static bool set_value(ParkingConfig *config, const char *key, const char *value)
{
    for (size_t i = 0; i < COUNT(INT_KEYS); i++) {
        if (strcmp(key, INT_KEYS[i].key) == 0) {
            int *field = (int *)(void *)((char *)config + INT_KEYS[i].offset);
            return parking_parse_int(value, INT_KEYS[i].minimum, INT_KEYS[i].maximum,
                                     field);
        }
    }
    for (size_t i = 0; i < COUNT(TEXT_KEYS); i++) {
        if (strcmp(key, TEXT_KEYS[i].key) == 0) {
            return copy_text((char *)config + TEXT_KEYS[i].offset, TEXT_KEYS[i].size,
                             value);
        }
    }
    if (strcmp(key, "log_level") == 0) {
        return parking_log_parse_level(value, &config->log_level);
    }
    if (strcmp(key, "log_to_journal") == 0) {
        config->log_to_journal = strcasecmp(value, "yes") == 0;
        return config->log_to_journal || strcasecmp(value, "no") == 0;
    }
    return false;
}

static bool read_settings(FILE *file, const char *path, ParkingConfig *config,
                          char error[CONFIG_ERROR_SIZE])
{
    char line[MAX_CONFIG_LINE];
    for (int number = 1; fgets(line, sizeof(line), file) != NULL; number++) {
        char *key = trim(line);
        if (*key == '\0' || *key == '#') {
            continue;
        }
        char *value = strchr(key, '=');
        if (value != NULL) {
            *value++ = '\0';
        }
        if (value == NULL || !set_value(config, trim(key), trim(value))) {
            (void)snprintf(error, CONFIG_ERROR_SIZE, "%.400s line %d: bad setting '%.40s'",
                           path, number, trim(key));
            return false;
        }
    }
    return true;
}

static bool join_path(char result[PATH_MAX], const char *directory, const char *name)
{
    int length = snprintf(result, PATH_MAX, "%s/%s", directory, name);
    return length > 0 && length < PATH_MAX;
}

/** Makes @p directory absolute, using the folder of the CONFIG file. */
static bool resolve_directory(char directory[PATH_MAX], const char *config_dir)
{
    char relative[PATH_MAX];
    if (directory[0] == '/') {
        return true;
    }
    (void)snprintf(relative, sizeof(relative), "%s", directory);
    return join_path(directory, config_dir, relative);
}

/** Creates a folder and its missing parents. */
static bool make_directory(const char *directory)
{
    char path[PATH_MAX];
    (void)snprintf(path, sizeof(path), "%s", directory);
    for (char *slash = strchr(path + 1, '/'); slash != NULL;
         slash = strchr(slash + 1, '/')) {
        *slash = '\0';
        if (mkdir(path, DIRECTORY_MODE) == -1 && errno != EEXIST) {
            return false;
        }
        *slash = '/';
    }
    return mkdir(path, DIRECTORY_MODE) == 0 || errno == EEXIST;
}

static bool complete_paths(const char *path, ParkingConfig *config)
{
    char config_dir[PATH_MAX];
    if (realpath(path, config_dir) == NULL) {
        return false;
    }
    *strrchr(config_dir, '/') = '\0';

    return resolve_directory(config->data_dir, config_dir) &&
           resolve_directory(config->log_dir, config_dir) &&
           join_path(config->db_file, config->data_dir, "parking.db") &&
           join_path(config->update_file, config->data_dir, "price_updates.csv") &&
           join_path(config->prices_file, config->data_dir, "prices.csv") &&
           join_path(config->pid_file, config->data_dir, "parking-db.pid") &&
           join_path(config->session_id_file, config->data_dir, "next_session_id") &&
           make_directory(config->data_dir) && make_directory(config->log_dir);
}

bool parking_config_load(const char *path, ParkingConfig *config,
                         char error[CONFIG_ERROR_SIZE])
{
    if (path == NULL) {
        path = PARKING_DEFAULT_CONFIG;
    }
    *config = DEFAULTS;

    FILE *file = fopen(path, "r");
    if (file == NULL) {
        (void)snprintf(error, CONFIG_ERROR_SIZE, "cannot open CONFIG file %.400s: %s",
                       path, strerror(errno));
        return false;
    }
    bool loaded = read_settings(file, path, config, error);
    (void)fclose(file);
    if (!loaded) {
        return false;
    }
    if (!complete_paths(path, config)) {
        (void)snprintf(error, CONFIG_ERROR_SIZE,
                       "cannot create the folders set in %.400s: %s", path,
                       strerror(errno));
        return false;
    }
    return true;
}
