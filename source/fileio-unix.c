/*
 * fileio-unix.c
 *
 * Demonstrates low-level UNIX / Linux File I/O using POSIX system call
 * wrappers (<fcntl.h> and <unistd.h>) on a file named "hello_file.txt".
 *
 * Unlike Windows kernel handles (HANDLE, which index into a process handle
 * table managed by the Object Manager) or C <stdio.h> FILE* streams (which add
 * user-space buffering on top of an OS descriptor), UNIX/Linux uses small,
 * non-negative integer file descriptors (fd) per process. Each open file
 * description in the kernel tracks its own file offset, status flags, and
 * reference to the underlying inode/vnode.
 *
 * Build example (Linux / BSD / MSYS2):
 *   gcc -Wall -Wextra -std=c17 -D_POSIX_C_SOURCE=200809L source/fileio-unix.c -o fileio-unix
 */

#define _POSIX_C_SOURCE 200809L /* Expose POSIX.1-2008 declarations cleanly */

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/*
 * Helper that writes all `total_bytes` from `data` to file descriptor `fd`.
 *
 * On UNIX/Linux, write() is allowed to write fewer bytes than requested
 * (a "partial write") or be interrupted by a signal before transferring any
 * data (failing with errno == EINTR). Looping until all bytes are written—and
 * retrying on EINTR—ensures complete writes even on pipes, signals, or short
 * transfers.
 */
static bool write_all_fd(int fd, const void *data, size_t total_bytes) {
    const unsigned char *cursor = (const unsigned char *)data;
    size_t remaining = total_bytes;

    while (remaining > 0) {
        ssize_t written = write(fd, cursor, remaining);

        if (written < 0) {
            /* Interrupted by a signal before writing; retry the write */
            if (errno == EINTR) {
                continue;
            }
            perror("[ERROR] write failed");
            return false;
        }

        /* A return value of 0 on write is unusual, so guard against spinning */
        if (written == 0) {
            fprintf(stderr, "[ERROR] write returned 0 with %zu bytes remaining\n", remaining);
            return false;
        }

        cursor += (size_t)written;
        remaining -= (size_t)written;
    }

    return true;
}

/*
 * Helper that reads up to `max_bytes - 1` from `fd` into `buf`, retrying on
 * EINTR and always NUL-terminating `buf` so it is safe to print as a C string.
 */
static bool read_all_fd(int fd, char *buf, size_t max_bytes, size_t *out_read) {
    size_t total_read = 0;

    if (max_bytes == 0) {
        return false;
    }

    while (total_read < max_bytes - 1) {
        ssize_t n = read(fd, buf + total_read, (max_bytes - 1) - total_read);

        if (n < 0) {
            /* Interrupted by a signal before reading any bytes; retry */
            if (errno == EINTR) {
                continue;
            }
            perror("[ERROR] read failed");
            return false;
        }

        /* 0 means End-Of-File (EOF) */
        if (n == 0) {
            break;
        }

        total_read += (size_t)n;
    }

    buf[total_read] = '\0';
    if (out_read != NULL) {
        *out_read = total_read;
    }
    return true;
}

int main(void) {
    const char *target_path = "hello_file.txt";
    const char *message =
        "Hello, file!\n"
        "Written via UNIX open(), write(), lseek(), read(), and close().\n";
    size_t message_len = strlen(message);

    /*
     * Step 1: Open (or create) hello_file.txt for reading and writing.
     *
     * Key flags to open():
     *   - O_RDWR: Open for both reading and writing.
     *   - O_CREAT: Create the file if it does not already exist.
     *   - O_TRUNC: If the file already exists and is a regular file, truncate
     *     its length to 0 bytes upon opening.
     *
     * Because O_CREAT is set, we pass a third argument `mode` specifying the
     * permission bits for the newly created file (masked by the process's
     * umask):
     *   - S_IRUSR | S_IWUSR (0600): owner read & write
     *   - S_IRGRP           (0040): group read
     *   - S_IROTH           (0004): others read
     *   -> 0644 (-rw-r--r--) before umask is applied.
     */
    int fd = open(
        target_path,
        O_RDWR | O_CREAT | O_TRUNC,
        S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH
    );

    /* open() returns -1 on failure and sets `errno` */
    if (fd < 0) {
        perror("[ERROR] open failed");
        return 1;
    }

    /*
     * Step 2: Write the text payload to hello_file.txt.
     * Each write advances the open file description's current offset in the
     * kernel so consecutive writes append sequentially.
     */
    if (!write_all_fd(fd, message, message_len)) {
        close(fd); /* Release the descriptor before exiting on error */
        return 1;
    }
    printf("Successfully wrote %zu bytes to %s (fd=%d)\n", message_len, target_path, fd);

    /*
     * Step 3: Seek back to offset 0 (the start of the file) using lseek().
     * Writing moved the current file offset to `message_len` (EOF). Without
     * seeking back to SEEK_SET + 0, read() would immediately hit EOF and read
     * 0 bytes.
     */
    off_t pos = lseek(fd, 0, SEEK_SET);
    if (pos == (off_t)-1) {
        perror("[ERROR] lseek failed");
        close(fd);
        return 1;
    }

    /*
     * Step 4: Read back the contents of hello_file.txt into a stack buffer.
     * Raw read() does not add a '\0' byte, so read_all_fd() reserves space
     * and terminates the buffer explicitly.
     */
    char read_buf[512];
    size_t bytes_read = 0;

    if (!read_all_fd(fd, read_buf, sizeof(read_buf), &bytes_read)) {
        close(fd);
        return 1;
    }

    printf("Read back %zu bytes from %s:\n---\n%s---\n",
           bytes_read, target_path, read_buf);

    /*
     * Step 5: Close the file descriptor.
     * close() removes this descriptor from the process's file descriptor table
     * and decrements the reference count on the open file description.
     * Leaving descriptors open leaks kernel/process resources (and can hit
     * per-process open-file limits like RLIMIT_NOFILE).
     */
    if (close(fd) != 0) {
        perror("[ERROR] close failed");
        return 1;
    }

    return 0;
}