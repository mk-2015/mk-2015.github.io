/*
 * fileio-stdlibc.c
 *
 * Demonstrates portable C Standard Library File I/O (<stdio.h>) on a file
 * named "hello_file.txt".
 *
 * Unlike Windows kernel handles (HANDLE, referencing a kernel object via the
 * process handle table) or UNIX/Linux file descriptors (int fd, referencing
 * an open file description in the kernel), <stdio.h> wraps the underlying OS
 * resource inside an opaque FILE object accessed via a FILE* stream pointer.
 *
 * A FILE stream adds user-space buffering (typically block-buffered for regular
 * files, line-buffered for interactive terminals, and unbuffered for stderr)
 * so small writes or reads do not trigger a separate OS syscall/API call on
 * every single call.
 *
 * Build examples:
 *   Linux / BSD / MSYS2:
 *     gcc -Wall -Wextra -std=c17 source/fileio-stdlibc.c -o fileio-stdlibc
 *   MSVC:
 *     cl /W4 /std:c17 source\fileio-stdlibc.c
 */

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    const char *target_path = "hello_file.txt";
    const char *greeting_line = "Hello, file!\n";
    const char *detail_line = "Written via C standard library <stdio.h> (fopen, fprintf, fseek, fgets, fclose).\n";

    /*
     * Step 1: Open (or create) hello_file.txt for reading and writing.
     *
     * Mode "w+" opens the file for both reading and writing, creating it if
     * it does not exist or truncating an existing file to length 0.
     *
     * Note on ISO C stream mode switching: when a stream is opened for both
     * reading and writing ("r+", "w+", "a+"), ISO C requires an intervening
     * file-positioning operation (such as fseek(), fsetpos(), or rewind())
     * between an output operation and a subsequent input operation (unless an
     * input operation already hit EOF).
     */
    FILE *fp = fopen(target_path, "w+");
    if (fp == NULL) {
        perror("[ERROR] fopen failed");
        return 1;
    }

    /*
     * Step 2a: Write formatted text using fprintf().
     * fprintf() formats arguments according to the format string and writes
     * them into the FILE stream's user-space buffer. It returns the number of
     * characters transmitted, or a negative value if an output error occurs.
     */
    int written_chars = fprintf(fp, "%s", greeting_line);
    if (written_chars < 0 || ferror(fp)) {
        perror("[ERROR] fprintf failed");
        fclose(fp); /* Always close open streams on error paths */
        return 1;
    }

    /*
     * Step 2b: Write raw/unformatted bytes using fwrite().
     * Unlike fprintf(), fwrite() copies `size * nmemb` bytes directly from the
     * buffer without format-string parsing. It returns the number of complete
     * elements (of size `size`) successfully written; if less than `nmemb`,
     * check ferror(fp).
     */
    size_t detail_len = strlen(detail_line);
    size_t items_written = fwrite(detail_line, 1, detail_len, fp);
    if (items_written != detail_len || ferror(fp)) {
        perror("[ERROR] fwrite failed");
        fclose(fp);
        return 1;
    }

    /*
     * Optional explicit flush: fflush(fp) pushes buffered user-space bytes
     * down to the underlying OS descriptor/handle immediately rather than
     * waiting for the buffer to fill or for fclose() to flush.
     */
    if (fflush(fp) != 0) {
        perror("[ERROR] fflush failed");
        fclose(fp);
        return 1;
    }

    printf("Successfully wrote %d + %zu bytes to %s\n",
           written_chars, items_written, target_path);

    /*
     * Step 3: Seek back to byte 0 (the beginning of the stream) via fseek().
     * Writing advanced the stream's position indicator to the end of the written
     * text. Seeking back to offset 0 with SEEK_SET both positions the read/write
     * cursor at the start and satisfies ISO C's rule between writing and reading
     * on a "+" stream.
     */
    if (fseek(fp, 0L, SEEK_SET) != 0) {
        perror("[ERROR] fseek failed");
        fclose(fp);
        return 1;
    }

    /*
     * Step 4: Read back the contents line by line using fgets().
     * fgets() reads at most `sizeof(line_buf) - 1` characters, stops after a
     * newline ('\n') or EOF, and always appends a NUL terminator ('\0') when
     * data is read—making it much safer than gets() or unbounded %s scans.
     */
    char line_buf[512];
    size_t total_lines = 0;

    printf("Read back from %s:\n---\n", target_path);
    while (fgets(line_buf, (int)sizeof(line_buf), fp) != NULL) {
        fputs(line_buf, stdout);
        total_lines++;
    }
    printf("---\n");

    /*
     * fgets() returns NULL both on EOF and on error—check ferror(fp) to
     * distinguish an actual read failure from reaching the end of the file.
     */
    if (ferror(fp)) {
        perror("[ERROR] fgets encountered a stream error");
        fclose(fp);
        return 1;
    }
    printf("Read %zu line(s) via fgets().\n", total_lines);

    /*
     * Step 5: Close the FILE stream.
     * fclose() flushes any remaining buffered output to the OS, releases the
     * user-space I/O buffer, closes the underlying OS file descriptor/handle,
     * and frees the FILE stream object. Failing to call fclose() can lose
     * unbuffered/flushed data or leak file descriptors.
     */
    if (fclose(fp) != 0) {
        perror("[ERROR] fclose failed");
        return 1;
    }

    return 0;
}