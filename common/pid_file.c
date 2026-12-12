/**
 * @file pid_file.c
 * @brief Implementation of the locked pid file.
 */
#define _POSIX_C_SOURCE 200809L

#include "pid_file.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#define PID_FILE_MODE 0640

int pid_file_lock(const char *path)
{
    int fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, PID_FILE_MODE);
    if (fd == -1) {
        return -1;
    }
    struct flock lock = {.l_type = F_WRLCK, .l_whence = SEEK_SET};
    if (fcntl(fd, F_SETLK, &lock) == -1 || ftruncate(fd, 0) == -1 ||
        dprintf(fd, "%ld\n", (long)getpid()) < 0) {
        int error = errno;
        (void)close(fd);
        errno = error;
        return -1;
    }
    return fd;
}

pid_t pid_file_owner(const char *path)
{
    int fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd == -1) {
        return 0;
    }
    struct flock lock = {.l_type = F_WRLCK, .l_whence = SEEK_SET};
    int result = fcntl(fd, F_GETLK, &lock);
    (void)close(fd);
    return result == -1 || lock.l_type == F_UNLCK ? 0 : lock.l_pid;
}
