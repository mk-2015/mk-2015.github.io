/*
 * fileio-windows.c
 *
 * Demonstrates low-level Windows File I/O using the Win32 API on a file
 * named "hello_file.txt".
 *
 * Unlike POSIX/UNIX file descriptors (which are small integers per process)
 * or C <stdio.h> FILE* streams (which add user-space buffering on top of an
 * OS descriptor/handle), Windows uses kernel handles (HANDLE). A HANDLE is an
 * opaque token referencing an entry in the process handle table, which in turn
 * points to a kernel object managed by the Windows Object Manager.
 *
 * Build examples:
 *   MinGW-w64 / MSYS2:
 *     gcc -Wall -Wextra -std=c17 source/fileio-windows.c -o fileio-windows.exe
 *   MSVC:
 *     cl /W4 /std:c17 source\fileio-windows.c
 */

#define WIN32_LEAN_AND_MEAN /* Exclude rarely-used Windows headers for faster, cleaner builds */
#include <windows.h>
#include <stdio.h>
#include <string.h>

/*
 * Helper that fetches the calling thread's last Win32 error code via
 * GetLastError(), asks Windows to format that error code into a readable
 * message string via FormatMessageA(), prints it to stderr, and frees the
 * system-allocated message buffer so we do not leak memory.
 */
static void print_win32_error(const char *step_name) {
    DWORD error_code = GetLastError();
    LPSTR message_buffer = NULL;

    DWORD chars_written = FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | /* Let Windows allocate the output buffer */
        FORMAT_MESSAGE_FROM_SYSTEM |     /* Pull text from system error tables */
        FORMAT_MESSAGE_IGNORE_INSERTS,   /* Treat insert sequences literally */
        NULL,
        error_code,
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        (LPSTR)&message_buffer,
        0,
        NULL
    );

    if (chars_written > 0 && message_buffer != NULL) {
        fprintf(stderr, "[ERROR] %s failed (Win32 error %lu): %s\n",
                step_name, (unsigned long)error_code, message_buffer);
    } else {
        fprintf(stderr, "[ERROR] %s failed (Win32 error %lu)\n",
                step_name, (unsigned long)error_code);
    }

    /*
     * Because FORMAT_MESSAGE_ALLOCATE_BUFFER was passed, Windows allocated
     * message_buffer using LocalAlloc; we must release it with LocalFree.
     */
    if (message_buffer != NULL) {
        LocalFree(message_buffer);
    }
}

/*
 * Helper that writes the entire buffer to hFile, looping if a partial write
 * ever occurs so that all requested bytes are persisted before returning.
 */
static BOOL write_all_bytes(HANDLE hFile, const void *data, DWORD total_bytes) {
    const BYTE *cursor = (const BYTE *)data;
    DWORD remaining = total_bytes;

    while (remaining > 0) {
        DWORD chunk_written = 0;

        /*
         * WriteFile() writes starting at the current file pointer position
         * and advances the file pointer by the number of bytes written.
         * Passing NULL for lpOverlapped uses synchronous I/O semantics.
         */
        if (!WriteFile(hFile, cursor, remaining, &chunk_written, NULL)) {
            print_win32_error("WriteFile");
            return FALSE;
        }

        /* Guard against an unexpected zero-byte progress stall */
        if (chunk_written == 0) {
            fprintf(stderr, "[ERROR] WriteFile made zero progress with %lu bytes remaining\n",
                    (unsigned long)remaining);
            return FALSE;
        }

        cursor += chunk_written;
        remaining -= chunk_written;
    }

    return TRUE;
}

int main(void) {
    /*
     * Wide-character path for "hello_file.txt". On Windows, *W (Unicode /
     * UTF-16) APIs like CreateFileW are preferred over *A (ANSI code-page)
     * APIs because they avoid code-page translation limits and support full
     * Unicode paths natively.
     */
    const wchar_t *target_path = L"hello_file.txt";

    /* Sample text written into hello_file.txt */
    const char *message =
        "Hello, file!\n"
        "Written via Windows CreateFileW and WriteFile.\n";
    size_t raw_len = strlen(message);

    /*
     * WriteFile expects byte count as a DWORD (unsigned 32-bit integer).
     * Check bounds explicitly before casting size_t to DWORD.
     */
    if (raw_len > MAXDWORD) {
        fprintf(stderr, "[ERROR] Message size exceeds DWORD maximum\n");
        return 1;
    }
    DWORD message_bytes = (DWORD)raw_len;

    /*
     * Step 1: Open (or create) hello_file.txt with read and write access.
     *
     * Key parameters to CreateFileW:
     *   - dwDesiredAccess: GENERIC_READ | GENERIC_WRITE allows both reading
     *     and writing through this handle.
     *   - dwShareMode: FILE_SHARE_READ lets other processes read the file
     *     while we have it open, while preventing conflicting writes/deletes.
     *   - lpSecurityAttributes: NULL uses default security descriptor and
     *     means child processes do not inherit this handle by default.
     *   - dwCreationDisposition: CREATE_ALWAYS creates a new file or
     *     truncates an existing hello_file.txt to zero length first.
     *   - dwFlagsAndAttributes: FILE_ATTRIBUTE_NORMAL sets standard attributes
     *     with no special caching/flag hints.
     *   - hTemplateFile: NULL because no attribute template file is used.
     */
    HANDLE hFile = CreateFileW(
        target_path,
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ,
        NULL,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );

    /*
     * Note: CreateFileW returns INVALID_HANDLE_VALUE on failure—NOT NULL.
     * Checking against INVALID_HANDLE_VALUE is essential.
     */
    if (hFile == INVALID_HANDLE_VALUE) {
        print_win32_error("CreateFileW");
        return 1;
    }

    /*
     * Step 2: Write our text payload into hello_file.txt.
     * After writing message_bytes bytes, the kernel's current file offset
     * for hFile sits at the end of what we just wrote (offset == message_bytes).
     */
    if (!write_all_bytes(hFile, message, message_bytes)) {
        CloseHandle(hFile); /* Always close open handles on error paths */
        return 1;
    }
    printf("Successfully wrote %lu bytes to hello_file.txt\n", (unsigned long)message_bytes);

    /*
     * Step 3: Seek back to byte 0 (the start of the file).
     * Because WriteFile moved the file pointer to the end of the written data,
     * reading immediately without seeking would start at EOF and read 0 bytes.
     * SetFilePointerEx uses a 64-bit LARGE_INTEGER distance so it works cleanly
     * on files larger than 4 GiB.
     */
    LARGE_INTEGER origin = {0};
    origin.QuadPart = 0;

    if (!SetFilePointerEx(hFile, origin, NULL, FILE_BEGIN)) {
        print_win32_error("SetFilePointerEx");
        CloseHandle(hFile);
        return 1;
    }

    /*
     * Step 4: Read back the contents of hello_file.txt to verify what was written.
     * Reserve 1 byte at the end of the stack buffer for the NUL terminator ('\0')
     * because ReadFile() writes raw bytes and does NOT NUL-terminate text.
     */
    char read_buf[512];
    DWORD bytes_read = 0;

    if (!ReadFile(hFile, read_buf, (DWORD)(sizeof(read_buf) - 1), &bytes_read, NULL)) {
        print_win32_error("ReadFile");
        CloseHandle(hFile);
        return 1;
    }
    read_buf[bytes_read] = '\0';

    printf("Read back %lu bytes from hello_file.txt:\n---\n%s---\n",
           (unsigned long)bytes_read, read_buf);

    /*
     * Step 5: Close the handle when finished.
     * CloseHandle() decrements the reference count on the underlying kernel file
     * object and frees the handle table entry in this process. Failing to close
     * handles leaks kernel resources and can keep files locked until process exit.
     */
    if (!CloseHandle(hFile)) {
        print_win32_error("CloseHandle");
        return 1;
    }

    return 0;
}