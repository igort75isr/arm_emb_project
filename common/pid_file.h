/**
 * @file pid_file.h
 * @brief A locked file that shows which process is the database.
 *
 * The lock disappears when the process ends for any reason, so the file never
 * names a process that is gone or that only reuses its number.
 */
#ifndef PARKING_PID_FILE_H
#define PARKING_PID_FILE_H

#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Locks the file for this process and writes its process id.
 * @return An open descriptor that keeps the lock, or -1. errno is EACCES or EAGAIN
 *         when another process holds the lock.
 */
int pid_file_lock(const char *path);

/** @return The process that holds the lock, or 0 when there is none. */
pid_t pid_file_owner(const char *path);

#ifdef __cplusplus
}
#endif

#endif
