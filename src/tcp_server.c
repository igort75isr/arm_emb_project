#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <netinet/in.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define DEFAULT_PORT 5000
#define MAX_EVENTS 64
#define MAX_CLIENTS 1024
/* Temporary in-memory session capacity until persistence is moved to SQL. */
#define MAX_DEVICES 10000
#define INPUT_SIZE 2048
#define OUTPUT_SIZE 4096

typedef struct {
    bool active;
    char client_ip[INET_ADDRSTRLEN];
    double start_latitude;
    double start_longitude;
    struct timespec started_at;
} ParkingSession;

typedef struct {
    int fd;
    char client_ip[INET_ADDRSTRLEN];
    char input[INPUT_SIZE];
    size_t input_length;
    char output[OUTPUT_SIZE];
    size_t output_length;
    bool close_after_write;
} ClientConnection;

static ParkingSession parking_sessions[MAX_DEVICES];
static ClientConnection client_connections[MAX_CLIENTS];

static int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1) {
        return -1;
    }
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

static void close_connection(int epoll_fd, ClientConnection *client)
{
    if (client->fd < 0) {
        return;
    }

    (void)epoll_ctl(epoll_fd, EPOLL_CTL_DEL, client->fd, NULL);
    close(client->fd);
    memset(client, 0, sizeof(*client));
    client->fd = -1;
}

static bool queue_response(ClientConnection *client, const char *response)
{
    size_t response_length = strlen(response);
    if (response_length > sizeof(client->output) - client->output_length) {
        return false;
    }

    memcpy(client->output + client->output_length, response, response_length);
    client->output_length += response_length;
    return true;
}

static bool record_event(const char *event, const ClientConnection *client,
                         const char *code, double latitude, double longitude,
                         long duration_seconds)
{
#ifdef LOCAL_UT
    const char *path = getenv("LOCAL_UT_RECORD_FILE");
    if (path == NULL || *path == '\0') {
        path = "build/local-ut/ut_records.jsonl";
    }

    FILE *records = fopen(path, "a");
    if (records == NULL) {
        perror("open LOCAL_UT record file");
        return false;
    }

    int result;
    if (strcmp(event, "start") == 0) {
        result = fprintf(records,
                         "{\"event\":\"start\",\"client\":\"%s\","
                         "\"latitude\":%.6f,\"longitude\":%.6f}\n",
                         client->client_ip, latitude, longitude);
    } else if (strcmp(event, "end") == 0) {
        result = fprintf(records,
                         "{\"event\":\"end\",\"client\":\"%s\","
                         "\"duration_sec\":%ld}\n",
                         client->client_ip, duration_seconds);
    } else {
        result = fprintf(records,
                         "{\"event\":\"error\",\"client\":\"%s\","
                         "\"code\":\"%s\"}\n",
                         client->client_ip, code);
    }

    if (result < 0 || fflush(records) == EOF) {
        perror("write LOCAL_UT record file");
        (void)fclose(records);
        return false;
    }
    if (fclose(records) == EOF) {
        perror("close LOCAL_UT record file");
        return false;
    }
#else
    (void)event;
    (void)client;
    (void)code;
    (void)latitude;
    (void)longitude;
    (void)duration_seconds;
#endif
    return true;
}

static bool queue_error(ClientConnection *client, const char *code,
                        const char *response)
{
    return record_event("error", client, code, 0.0, 0.0, 0) &&
           queue_response(client, response);
}

static int update_client_events(int epoll_fd, const ClientConnection *client)
{
    struct epoll_event event = {
        .events = EPOLLIN | EPOLLRDHUP,
        .data.fd = client->fd
    };

    if (client->output_length > 0) {
        event.events |= EPOLLOUT;
    }

    return epoll_ctl(epoll_fd, EPOLL_CTL_MOD, client->fd, &event);
}

static ParkingSession *find_session(const char *client_ip)
{
    for (size_t i = 0; i < MAX_DEVICES; i++) {
        if (parking_sessions[i].active &&
            strcmp(parking_sessions[i].client_ip, client_ip) == 0) {
            return &parking_sessions[i];
        }
    }
    return NULL;
}

static ParkingSession *allocate_session(void)
{
    for (size_t i = 0; i < MAX_DEVICES; i++) {
        if (!parking_sessions[i].active) {
            return &parking_sessions[i];
        }
    }
    return NULL;
}

static char *trim_whitespace(char *text)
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

static bool parse_start_coordinates(char *arguments, double *latitude,
                                    double *longitude)
{
    char *cursor = arguments;
    char *end = NULL;

    errno = 0;
    *latitude = strtod(cursor, &end);
    if (cursor == end || errno == ERANGE || !isfinite(*latitude)) {
        return false;
    }

    cursor = end;
    while (isspace((unsigned char)*cursor) || *cursor == ',') {
        cursor++;
    }

    errno = 0;
    *longitude = strtod(cursor, &end);
    if (cursor == end || errno == ERANGE || !isfinite(*longitude)) {
        return false;
    }

    while (isspace((unsigned char)*end)) {
        end++;
    }

    return *end == '\0' &&
           *latitude >= -90.0 && *latitude <= 90.0 &&
           *longitude >= -180.0 && *longitude <= 180.0;
}

static bool process_request(ClientConnection *client, char *request)
{
    char response[256];
    char *line = trim_whitespace(request);
    char *separator = line;

    while (*separator != '\0' && !isspace((unsigned char)*separator)) {
        separator++;
    }

    char *arguments = separator;
    if (*separator != '\0') {
        *separator++ = '\0';
        arguments = trim_whitespace(separator);
    }

    if (strcasecmp(line, "START") == 0) {
        double latitude;
        double longitude;
        if (!parse_start_coordinates(arguments, &latitude, &longitude)) {
            return queue_error(client, "INVALID_START",
                "ERROR INVALID_START Expected: START <latitude> <longitude>\n");
        }

        if (find_session(client->client_ip) != NULL) {
            return queue_error(client, "PARKING_ALREADY_STARTED",
                               "ERROR PARKING_ALREADY_STARTED\n");
        }

        ParkingSession *session = allocate_session();
        if (session == NULL) {
            return queue_error(client, "SERVER_SESSION_CAPACITY",
                               "ERROR SERVER_SESSION_CAPACITY\n");
        }

        if (clock_gettime(CLOCK_MONOTONIC, &session->started_at) == -1) {
            return queue_error(client, "SERVER_CLOCK_FAILURE",
                               "ERROR SERVER_CLOCK_FAILURE\n");
        }

        session->active = true;
        (void)snprintf(session->client_ip, sizeof(session->client_ip), "%s",
                       client->client_ip);
        session->start_latitude = latitude;
        session->start_longitude = longitude;

        (void)snprintf(response, sizeof(response),
                       "OK PARKING_STARTED lat=%.6f lon=%.6f\n",
                       latitude, longitude);
        printf("[START] client=%s lat=%.6f lon=%.6f\n",
               client->client_ip, latitude, longitude);
        if (!record_event("start", client, NULL, latitude, longitude, 0)) {
            memset(session, 0, sizeof(*session));
            return false;
        }
        return queue_response(client, response);
    }

    if (strcasecmp(line, "END") == 0) {
        if (*arguments != '\0') {
            return queue_error(client, "INVALID_END",
                               "ERROR INVALID_END Expected: END\n");
        }

        ParkingSession *session = find_session(client->client_ip);
        if (session == NULL) {
            return queue_error(client, "NO_ACTIVE_PARKING",
                               "ERROR NO_ACTIVE_PARKING\n");
        }

        struct timespec ended_at;
        if (clock_gettime(CLOCK_MONOTONIC, &ended_at) == -1) {
            return queue_error(client, "SERVER_CLOCK_FAILURE",
                               "ERROR SERVER_CLOCK_FAILURE\n");
        }

        double elapsed = (double)(ended_at.tv_sec - session->started_at.tv_sec) +
                         (double)(ended_at.tv_nsec - session->started_at.tv_nsec) /
                             1000000000.0;
        if (elapsed < 0.0) {
            elapsed = 0.0;
        }

        long duration_seconds = (long)elapsed;
        printf("[END] client=%s duration_sec=%ld\n",
               client->client_ip, duration_seconds);
        if (!record_event("end", client, NULL, 0.0, 0.0, duration_seconds)) {
            return false;
        }
        memset(session, 0, sizeof(*session));

        (void)snprintf(response, sizeof(response),
                       "OK PARKING_ENDED duration_sec=%ld "
                       "price=UNCONFIGURED currency=UNSET\n",
                       duration_seconds);
        return queue_response(client, response);
    }

    return queue_error(client, "UNKNOWN_COMMAND",
        "ERROR UNKNOWN_COMMAND Use START <latitude> <longitude> or END\n");
}

static bool process_complete_lines(ClientConnection *client)
{
    char *newline;
    while ((newline = memchr(client->input, '\n', client->input_length)) != NULL) {
        size_t line_length = (size_t)(newline - client->input);
        if (line_length >= INPUT_SIZE) {
            return false;
        }

        char request[INPUT_SIZE];
        memcpy(request, client->input, line_length);
        request[line_length] = '\0';

        size_t consumed = line_length + 1;
        size_t remaining = client->input_length - consumed;
        memmove(client->input, client->input + consumed, remaining);
        client->input_length = remaining;

        if (!process_request(client, request)) {
            return false;
        }
    }
    return true;
}

static bool read_from_client(ClientConnection *client)
{
    for (;;) {
        if (client->input_length == sizeof(client->input) - 1) {
            if (!queue_error(client, "REQUEST_TOO_LONG",
                             "ERROR REQUEST_TOO_LONG\n")) {
                return false;
            }
            client->close_after_write = true;
            return true;
        }

        ssize_t bytes_read = recv(client->fd,
                                  client->input + client->input_length,
                                  sizeof(client->input) - 1 - client->input_length,
                                  0);
        if (bytes_read > 0) {
            client->input_length += (size_t)bytes_read;
            client->input[client->input_length] = '\0';
            if (!process_complete_lines(client)) {
                return false;
            }
            continue;
        }

        if (bytes_read == 0) {
            client->close_after_write = true;
            return true;
        }

        if (errno == EINTR) {
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return true;
        }
        perror("recv");
        return false;
    }
}

static bool write_to_client(ClientConnection *client)
{
    while (client->output_length > 0) {
        ssize_t bytes_written = send(client->fd, client->output,
                                     client->output_length, MSG_NOSIGNAL);
        if (bytes_written > 0) {
            size_t remaining = client->output_length - (size_t)bytes_written;
            memmove(client->output, client->output + bytes_written, remaining);
            client->output_length = remaining;
            continue;
        }

        if (bytes_written == -1 && errno == EINTR) {
            continue;
        }
        if (bytes_written == -1 &&
            (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return true;
        }
        if (bytes_written == 0) {
            return false;
        }
        perror("send");
        return false;
    }
    return true;
}

static ClientConnection *allocate_client_slot(void)
{
    for (size_t i = 0; i < MAX_CLIENTS; i++) {
        if (client_connections[i].fd == -1) {
            return &client_connections[i];
        }
    }
    return NULL;
}

static void accept_clients(int epoll_fd, int listen_fd)
{
    for (;;) {
        struct sockaddr_in peer_address;
        socklen_t peer_length = sizeof(peer_address);
        int client_fd = accept(listen_fd, (struct sockaddr *)&peer_address,
                               &peer_length);
        if (client_fd == -1) {
            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return;
            }
            perror("accept");
            return;
        }

        ClientConnection *client = allocate_client_slot();
        if (client == NULL || set_nonblocking(client_fd) == -1) {
            if (client == NULL) {
                fprintf(stderr, "Maximum client count reached; rejecting connection\n");
            } else {
                perror("set_nonblocking(client)");
            }
            close(client_fd);
            continue;
        }

        memset(client, 0, sizeof(*client));
        client->fd = client_fd;
        if (inet_ntop(AF_INET, &peer_address.sin_addr, client->client_ip,
                      sizeof(client->client_ip)) == NULL) {
            perror("inet_ntop");
            close(client_fd);
            client->fd = -1;
            continue;
        }

        struct epoll_event event = {
            .events = EPOLLIN | EPOLLRDHUP,
            .data.fd = client_fd
        };
        if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, client_fd, &event) == -1) {
            perror("epoll_ctl(ADD client)");
            close(client_fd);
            client->fd = -1;
            continue;
        }

        printf("[CONNECTED] client=%s fd=%d\n", client->client_ip, client_fd);
    }
}

static int parse_port(int argc, char **argv, uint16_t *port)
{
    if (argc == 1) {
        *port = DEFAULT_PORT;
        return 0;
    }
    if (argc != 3 || strcmp(argv[1], "-p") != 0) {
        fprintf(stderr, "Usage: %s [-p port]\n", argv[0]);
        return -1;
    }

    char *end = NULL;
    errno = 0;
    long parsed_port = strtol(argv[2], &end, 10);
    if (errno == ERANGE || end == argv[2] || *end != '\0' ||
        parsed_port < 1 || parsed_port > 65535) {
        fprintf(stderr, "Invalid port: %s\n", argv[2]);
        return -1;
    }

    *port = (uint16_t)parsed_port;
    return 0;
}

int main(int argc, char **argv)
{
    uint16_t port;
    if (parse_port(argc, argv, &port) == -1) {
        return EXIT_FAILURE;
    }

    for (size_t i = 0; i < MAX_CLIENTS; i++) {
        client_connections[i].fd = -1;
    }

    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    int reuse_address = 1;
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &reuse_address,
                   sizeof(reuse_address)) == -1) {
        perror("setsockopt(SO_REUSEADDR)");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    if (set_nonblocking(listen_fd) == -1) {
        perror("set_nonblocking(listener)");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    struct sockaddr_in server_address = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_ANY),
        .sin_port = htons(port)
    };
    if (bind(listen_fd, (struct sockaddr *)&server_address,
             sizeof(server_address)) == -1) {
        perror("bind");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    if (listen(listen_fd, SOMAXCONN) == -1) {
        perror("listen");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    int epoll_fd = epoll_create1(0);
    if (epoll_fd == -1) {
        perror("epoll_create1");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    struct epoll_event listen_event = {
        .events = EPOLLIN,
        .data.fd = listen_fd
    };
    if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, listen_fd, &listen_event) == -1) {
        perror("epoll_ctl(ADD listener)");
        close(epoll_fd);
        close(listen_fd);
        return EXIT_FAILURE;
    }

    printf("Parking TCP server listening on port %u\n", (unsigned int)port);
    struct epoll_event events[MAX_EVENTS];

    for (;;) {
        int event_count = epoll_wait(epoll_fd, events, MAX_EVENTS, -1);
        if (event_count == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("epoll_wait");
            break;
        }

        for (int i = 0; i < event_count; i++) {
            int fd = events[i].data.fd;
            if (fd == listen_fd) {
                accept_clients(epoll_fd, listen_fd);
                continue;
            }

            ClientConnection *client = NULL;
            for (size_t j = 0; j < MAX_CLIENTS; j++) {
                if (client_connections[j].fd == fd) {
                    client = &client_connections[j];
                    break;
                }
            }
            if (client == NULL) {
                continue;
            }

            bool keep_connection = true;
            uint32_t flags = events[i].events;
            if ((flags & (EPOLLERR | EPOLLHUP)) != 0) {
                keep_connection = false;
            }
            if (keep_connection && (flags & EPOLLIN) != 0) {
                keep_connection = read_from_client(client);
            }
            if (keep_connection && (flags & EPOLLOUT) != 0) {
                keep_connection = write_to_client(client);
            }

            if (keep_connection && client->close_after_write &&
                client->output_length == 0) {
                keep_connection = false;
            }
            if (keep_connection && update_client_events(epoll_fd, client) == -1) {
                perror("epoll_ctl(MOD client)");
                keep_connection = false;
            }
            if (!keep_connection) {
                printf("[DISCONNECTED] client=%s fd=%d\n",
                       client->client_ip, client->fd);
                close_connection(epoll_fd, client);
            }
        }
    }

    for (size_t i = 0; i < MAX_CLIENTS; i++) {
        close_connection(epoll_fd, &client_connections[i]);
    }
    close(epoll_fd);
    close(listen_fd);
    return EXIT_FAILURE;
}
