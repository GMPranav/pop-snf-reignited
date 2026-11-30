#include "log_tee.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <windows.h>

static int s_orig_stdout = -1;
static int s_orig_stderr = -1;
static FILE *s_log_file = NULL;
static FILE *s_archive_log_file = NULL;
static HANDLE s_pipe_read = NULL;
static HANDLE s_pipe_write = NULL;

static unsigned __stdcall log_tee_thread(void *arg) {
    char buf[4096];
    DWORD bytes = 0;
    while (ReadFile(s_pipe_read, buf, sizeof(buf) - 1, &bytes, NULL) && bytes > 0) {
        buf[bytes] = '\0';
        if (s_orig_stdout >= 0) {
            _write(s_orig_stdout, buf, bytes);
        }
        if (s_log_file) {
            fwrite(buf, 1, bytes, s_log_file);
            fflush(s_log_file);
        }
        if (s_archive_log_file) {
            fwrite(buf, 1, bytes, s_archive_log_file);
            fflush(s_archive_log_file);
        }
    }
    return 0;
}

void log_tee_start(void) {
    _mkdir("logs");

    s_log_file = fopen("pop_pc.log", "wb");

    time_t now = time(NULL);
    struct tm tm_buf;
    memset(&tm_buf, 0, sizeof(tm_buf));
    struct tm *t = (localtime_s(&tm_buf, &now) == 0) ? &tm_buf : NULL;
    char archive_path[256];
    if (t) {
        snprintf(archive_path, sizeof(archive_path), "logs/pop_pc_%04d%02d%02d_%02d%02d%02d.log",
                 t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
                 t->tm_hour, t->tm_min, t->tm_sec);
    } else {
        snprintf(archive_path, sizeof(archive_path), "logs/pop_pc_latest.log");
    }
    s_archive_log_file = fopen(archive_path, "wb");

    HANDLE hRead, hWrite;
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    if (CreatePipe(&hRead, &hWrite, &sa, 0)) {
        s_pipe_read = hRead;
        s_pipe_write = hWrite;

        s_orig_stdout = _dup(_fileno(stdout));
        s_orig_stderr = _dup(_fileno(stderr));

        int write_fd = _open_osfhandle((intptr_t)hWrite, _O_WRONLY | _O_TEXT);
        if (write_fd >= 0) {
            _dup2(write_fd, _fileno(stdout));
            _dup2(write_fd, _fileno(stderr));
            /* write_fd is now redundant — stdout/stderr own the underlying handle.
             * Close it to avoid leaking a file descriptor. */
            _close(write_fd);
            setvbuf(stdout, NULL, _IONBF, 0);
            setvbuf(stderr, NULL, _IONBF, 0);

            uintptr_t th = _beginthreadex(NULL, 0, log_tee_thread, NULL, 0, NULL);
            if (th) CloseHandle((HANDLE)th);
        }
    }

}

void log_tee_close(void) {
    if (s_log_file) {
        fclose(s_log_file);
        s_log_file = NULL;
    }
    if (s_archive_log_file) {
        fclose(s_archive_log_file);
        s_archive_log_file = NULL;
    }
}
