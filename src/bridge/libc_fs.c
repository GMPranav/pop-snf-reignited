#include "libc_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>

/* --- Missing-asset tracking -----------------------------------------------
 * Every fopen() that fails gets recorded here (deduplicated by sanitized
 * path) along with the guest lr of its first failing call, so a single
 * summary at shutdown tells you every asset the port is missing and which
 * subsystem asked for it, instead of scrolling through possibly hundreds
 * of repeated fopen-failed lines across a whole session. */
#define MISSING_ASSET_TABLE_SIZE 128

typedef struct {
    char     path[128];
    uint32_t first_lr;
    uint32_t count;
    uint32_t first_scene;
    uint32_t first_frame;
} missing_asset_t;

static missing_asset_t g_missing_assets[MISSING_ASSET_TABLE_SIZE];
static int g_missing_asset_count = 0;

static bool record_missing_asset(const char *path, uint32_t lr) {
    if (!s_libc_debug_mode) return false;
    for (int i = 0; i < g_missing_asset_count; ++i) {
        if (strcmp(g_missing_assets[i].path, path) == 0) {
            g_missing_assets[i].count++;
            return false;
        }
    }
    if (g_missing_asset_count < MISSING_ASSET_TABLE_SIZE) {
        missing_asset_t *m = &g_missing_assets[g_missing_asset_count++];
        size_t len = strnlen(path, sizeof(m->path) - 1);
        memcpy(m->path, path, len);
        m->path[len] = '\0';
        m->first_lr = lr;
        m->count = 1;
        m->first_scene = g_ctx_scene;
        m->first_frame = g_ctx_frame;
        return true;
    }
    return false;
}

void bridge_libc_dump_missing_assets(void) {
    if (!s_libc_debug_mode) return;
    if (g_missing_asset_count == 0) {
        fprintf(stderr, "[ASSETS] No missing-asset fopen() failures this run.\n");
        return;
    }
    fprintf(stderr, "[ASSETS] %d distinct missing file(s) requested this run:\n", g_missing_asset_count);
    for (int i = 0; i < g_missing_asset_count; ++i) {
        fprintf(stderr, "  '%s'  (requested %u time(s), first from lr=0x%08X, frame=%u scene=0x%08X)\n",
                g_missing_assets[i].path, g_missing_assets[i].count, g_missing_assets[i].first_lr,
                g_missing_assets[i].first_frame, g_missing_assets[i].first_scene);
    }
}

uint32_t wrap_fopen(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0 || !r1) return 0;
    const char *raw_path = (const char*)G_PTR(r0);
    const char *mode = (const char*)G_PTR(r1);
    char path[PATH_MAX];
    sanitize_path(path, raw_path, sizeof(path));

    /* --- Android system font: read a Windows font in its place --- */
    const char *font = android_is_font_file(raw_path) && mode[0] == 'r' && !strchr(mode, '+')
                           ? android_font_host_path() : NULL;
    if (font) {
        FILE *ff = fopen(font, mode);
        if (!ff) return 0;
        uint32_t fd = alloc_fd(ff);
        if (!fd) fclose(ff);
        return fd;
    }

    /* --- Android .nomedia exclusion file: redirect to null device --- */
    if (is_nomedia_path(path, raw_path)) {
        FILE *nf = open_null_device(mode);
        if (nf) {
            uint32_t fd = alloc_fd(nf);
            if (fd) return fd;
            fclose(nf);
        }
        return 0;
    }

    /* --- Virtual In-Memory Temporary Files (~temp*.xkv) --- */
    if (is_temp_vfs_path(path, raw_path)) {
        uint32_t vfd = mem_vfs_open(path, mode);
        if (!vfd && raw_path && strcmp(path, raw_path) != 0) {
            vfd = mem_vfs_open(raw_path, mode);
        }
        return vfd;
    }

    /* --- Primary Asset Archive: intercept opens of S3DMain.stk --- */
    if (path_is_stk(path) || path_is_stk(raw_path)) {
        /* Open the real FILE* once and reuse it forever */
        if (!g_stk_file) {
            g_stk_file = fopen(path, "rb");
            if (!g_stk_file) g_stk_file = fopen(raw_path, "rb");
            if (g_stk_file && !g_stk_path[0]) {
                /* Remember whichever path worked for potential reopen */
                strncpy(g_stk_path, path, sizeof(g_stk_path) - 1);
            }
            if (!g_stk_file) {
                fprintf(stderr, "[-] fopen STK failed: '%s' (sanitized: '%s')\n", raw_path, path);
                return 0;
            }
        }
        uint32_t vfd = stk_vfd_open();
        return vfd; /* always valid now - eviction fallback ensures non-zero */
    }

    /* --- Loose File Override: check if file exists directly on disk --- */
    FILE *f = fopen_loose_override(path, raw_path, mode);
    if (f) {
        uint32_t fd = alloc_fd(f);
        if (!fd) { fclose(f); return 0; }
        return fd;
    }

    /* --- S3DMain.stk Primary VFS Fallthrough ---
     * In ShiVa3D, S3DMain.stk is the primary container for all assets. The engine's
     * asset loader probes for loose files first as an override; returning 0 immediately
     * directs the engine to read the asset from its internal STK archive without error. */
    if (is_asset_path(path, raw_path)) {
        static int s_verbose_assets = -1;
        if (s_verbose_assets == -1) {
            s_verbose_assets = (getenv("SNF_VERBOSE_ASSETS") != NULL) ? 1 : 0;
        }
        if (s_verbose_assets) {
            fprintf(stderr, "[ASSETS] Loose asset not found, delegating to S3DMain.stk: '%s'\n", raw_path);
        }
        return 0;
    }

    /* Optional engine configs that default gracefully if absent */
    if (is_optional_config(path, raw_path)) {
        return 0;
    }

    /* Genuinely unexpected missing file */
    if (record_missing_asset(path, g_guest_lr)) {
        fprintf(stderr, "[-] fopen failed: '%s' (sanitized: '%s', mode: '%s')\n", raw_path, path, mode);
    }
    return 0;
}

uint32_t wrap_fclose(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (is_mem_vfd(r0)) {
        mem_vfs_close(r0);
        return 0;
    }
    /* Virtual STK handle: just free the slot, don't close the shared FILE* */
    if (is_stk_vfd(r0)) {
        int s = stk_slot(r0);
        g_stk_pos[s] = -1;
        return 0;
    }
    FILE *f = get_fd(img, r0);
    if (f && r0 >= 3) {
        fclose(f);
        free_fd(r0);
    }
    return 0;
}

/* Seek the shared STK FILE* to the slot's saved position, perform I/O,
 * then save the new position back into the slot. Returns the new pos or -1.
 * Caller must hold the FILE* exclusively (single-threaded engine). */
static int64_t stk_seek_to(int slot) {
    FILE *f = stk_ensure_open();
    if (!f || g_stk_pos[slot] < 0) return -1;
#ifdef _WIN32
    return (_fseeki64(f, g_stk_pos[slot], SEEK_SET) == 0) ? g_stk_pos[slot] : -1;
#else
    return (fseek(f, (long)g_stk_pos[slot], SEEK_SET) == 0) ? g_stk_pos[slot] : -1;
#endif
}

uint32_t wrap_fread(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (is_mem_vfd(r3)) {
        if (!r0 || r1 == 0 || r2 == 0) return 0;
        size_t total_bytes = (size_t)r1 * (size_t)r2;
        size_t bytes_read = mem_vfs_read(r3, G_PTR(r0), total_bytes);
        return (uint32_t)(bytes_read / r1);
    }
    if (is_stk_vfd(r3)) {
        int s = stk_slot(r3);
        FILE *sf = stk_ensure_open();
        if (!r0 || !sf || stk_seek_to(s) < 0) return 0;
        size_t n = fread(G_PTR(r0), r1, r2, sf);
#ifdef _WIN32
        g_stk_pos[s] = _ftelli64(sf);
#else
        g_stk_pos[s] = ftell(sf);
#endif
        return (uint32_t)n;
    }
    FILE *f = get_fd(img, r3);
    return (f && r0) ? (uint32_t)fread(G_PTR(r0), r1, r2, f) : 0;
}

uint32_t wrap_fwrite(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (is_mem_vfd(r3)) {
        if (!r0 || r1 == 0 || r2 == 0) return 0;
        size_t total_bytes = (size_t)r1 * (size_t)r2;
        size_t bytes_written = mem_vfs_write(r3, G_PTR(r0), total_bytes);
        return (uint32_t)(bytes_written / r1);
    }
    /* STK is read-only; fall through to normal path (will be NULL) */
    FILE *f = get_fd(img, r3);
    return (f && r0) ? (uint32_t)fwrite(G_PTR(r0), r1, r2, f) : 0;
}

uint32_t wrap_fseek(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (is_mem_vfd(r0)) {
        return (uint32_t)mem_vfs_seek(r0, (int64_t)(int32_t)r1, (int)r2);
    }
    if (is_stk_vfd(r0)) {
        int s = stk_slot(r0);
        FILE *sf = stk_ensure_open();
        if (!sf || g_stk_pos[s] < 0) return (uint32_t)-1;
        /* Compute new position without actually seeking (save for later) */
        int64_t base = 0;
        int whence = (int)r2;
        if (whence == SEEK_SET) {
            base = 0;
        } else if (whence == SEEK_CUR) {
            base = g_stk_pos[s];
        } else if (whence == SEEK_END) {
            /* Need real file size */
#ifdef _WIN32
            _fseeki64(sf, 0, SEEK_END);
            base = _ftelli64(sf);
#else
            fseek(sf, 0, SEEK_END);
            base = ftell(sf);
#endif
        }
        int64_t offset = (int64_t)(int32_t)r1;
        int64_t newpos = base + offset;
        if (newpos < 0) newpos = 0;
        g_stk_pos[s] = newpos;
        return 0;
    }
    FILE *f = get_fd(img, r0);
#ifdef _WIN32
    return f ? (uint32_t)_fseeki64(f, (int64_t)(int32_t)r1, (int)r2) : (uint32_t)-1;
#else
    return f ? (uint32_t)fseek(f, (long)r1, (int)r2) : (uint32_t)-1;
#endif
}

uint32_t wrap_ftell(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (is_mem_vfd(r0)) {
        return (uint32_t)mem_vfs_tell(r0);
    }
    if (is_stk_vfd(r0)) {
        int s = stk_slot(r0);
        return (g_stk_pos[s] >= 0) ? (uint32_t)g_stk_pos[s] : (uint32_t)-1;
    }
    FILE *f = get_fd(img, r0);
#ifdef _WIN32
    return f ? (uint32_t)_ftelli64(f) : (uint32_t)-1;
#else
    return f ? (uint32_t)ftell(f) : (uint32_t)-1;
#endif
}

uint32_t wrap_fflush(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (is_mem_vfd(r0) || is_stk_vfd(r0)) return 0;
    FILE *f = get_fd(img, r0);
    return f ? (uint32_t)fflush(f) : 0;
}

uint32_t wrap_fgetc(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (is_mem_vfd(r0)) {
        return (uint32_t)mem_vfs_getc(r0);
    }
    if (is_stk_vfd(r0)) {
        int s = stk_slot(r0);
        FILE *sf = stk_ensure_open();
        if (!sf || stk_seek_to(s) < 0) return (uint32_t)-1;
        int c = fgetc(sf);
#ifdef _WIN32
        g_stk_pos[s] = _ftelli64(sf);
#else
        g_stk_pos[s] = ftell(sf);
#endif
        return (uint32_t)c;
    }
    FILE *f = get_fd(img, r0);
    return f ? (uint32_t)fgetc(f) : (uint32_t)-1;
}

uint32_t wrap_fputc(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (is_mem_vfd(r1)) {
        return (uint32_t)mem_vfs_putc(r1, (int)r0);
    }
    FILE *f = get_fd(img, r1);
    return f ? (uint32_t)fputc((int)r0, f) : (uint32_t)-1;
}

uint32_t wrap_fgets(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (is_mem_vfd(r2)) {
        return mem_vfs_gets(r2, (char*)G_PTR(r0), (int)r1) ? r0 : 0;
    }
    FILE *f = get_fd(img, r2);
    if (f && r0) {
        char *res = fgets((char*)G_PTR(r0), (int)r1, f);
        return res ? r0 : 0;
    }
    return 0;
}

uint32_t wrap_fputs(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (is_mem_vfd(r1)) {
        return (uint32_t)mem_vfs_puts(r1, (const char*)G_PTR(r0));
    }
    FILE *f = get_fd(img, r1);
    const char *str = (const char*)G_PTR(r0);
    return (f && str) ? (uint32_t)fputs(str, f) : (uint32_t)-1;
}

uint32_t wrap_ungetc(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    FILE *f = get_fd(img, r1);
    return f ? (uint32_t)ungetc((int)r0, f) : (uint32_t)-1;
}

uint32_t wrap_ferror(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (is_mem_vfd(r0) || is_stk_vfd(r0)) return 0;
    FILE *f = get_fd(img, r0);
    return f ? (uint32_t)ferror(f) : 0;
}

uint32_t wrap_setvbuf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    return 0;
}

/* POSIX File descriptor operations */
uint32_t wrap_open(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0) return (uint32_t)-1;
    const char *raw_path = (const char*)G_PTR(r0);
    char path[PATH_MAX];
    sanitize_path(path, raw_path, sizeof(path));

    int flags = r1 & 3;
    const char *mode = "rb";
    if (flags == 1) mode = "wb";
    else if (flags == 2) mode = "r+b";
    if (r1 & 0x200) mode = "wb";

    /* --- Android .nomedia exclusion file: redirect to null device --- */
    if (is_nomedia_path(path, raw_path)) {
        FILE *nf = open_null_device(mode);
        if (nf) {
            uint32_t fd = alloc_fd(nf);
            if (fd) return fd;
            fclose(nf);
        }
        return (uint32_t)-1;
    }

    /* --- Virtual In-Memory Temporary Files (~temp*.xkv) --- */
    if (is_temp_vfs_path(path, raw_path)) {
        uint32_t vfd = mem_vfs_open(path, mode);
        if (!vfd && raw_path && strcmp(path, raw_path) != 0) {
            vfd = mem_vfs_open(raw_path, mode);
        }
        return vfd ? vfd : (uint32_t)-1;
    }

    /* Also intercept STK opens via POSIX open() */
    if (path_is_stk(path) || path_is_stk(raw_path)) {
        if (!g_stk_file) {
            g_stk_file = fopen(path, "rb");
            if (!g_stk_file) g_stk_file = fopen(raw_path, "rb");
            if (!g_stk_file) return (uint32_t)-1;
        }
        uint32_t vfd = stk_vfd_open();
        return vfd ? vfd : (uint32_t)-1;
    }

    FILE *f = fopen_loose_override(path, raw_path, mode);
    if (f) {
        uint32_t fd = alloc_fd(f);
        if (!fd) { fclose(f); return (uint32_t)-1; }
        return fd;
    }
    if (!is_asset_path(path, raw_path) && !is_optional_config(path, raw_path)) {
        fprintf(stderr, "[-] open failed: '%s' (sanitized: '%s')\n", raw_path, path);
    }
    return (uint32_t)-1;
}

uint32_t wrap_close(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    return wrap_fclose(img, r0, r1, r2, r3, sp);
}

uint32_t wrap_read(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (is_mem_vfd(r0)) {
        if (!r1) return (uint32_t)-1;
        return (uint32_t)mem_vfs_read(r0, G_PTR(r1), r2);
    }
    if (is_stk_vfd(r0)) {
        int s = stk_slot(r0);
        if (!r1 || !g_stk_file || stk_seek_to(s) < 0) return (uint32_t)-1;
        size_t n = fread(G_PTR(r1), 1, r2, g_stk_file);
#ifdef _WIN32
        g_stk_pos[s] = _ftelli64(g_stk_file);
#else
        g_stk_pos[s] = ftell(g_stk_file);
#endif
        return (uint32_t)n;
    }
    FILE *f = get_fd(img, r0);
    if (f && r1) return (uint32_t)fread(G_PTR(r1), 1, r2, f);
    return (uint32_t)-1;
}

uint32_t wrap_write(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (is_mem_vfd(r0)) {
        if (!r1) return (uint32_t)-1;
        return (uint32_t)mem_vfs_write(r0, G_PTR(r1), r2);
    }
    FILE *f = get_fd(img, r0);
    if (f && r1) return (uint32_t)fwrite(G_PTR(r1), 1, r2, f);
    return (uint32_t)-1;
}

uint32_t wrap_lseek(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (is_mem_vfd(r0)) {
        if (mem_vfs_seek(r0, (int64_t)(int32_t)r1, (int)r2) == 0) {
            return (uint32_t)mem_vfs_tell(r0);
        }
        return (uint32_t)-1;
    }
    if (is_stk_vfd(r0)) {
        /* Reuse fseek logic then return new position */
        wrap_fseek(img, r0, r1, r2, r3, sp);
        return (uint32_t)g_stk_pos[stk_slot(r0)];
    }
    FILE *f = get_fd(img, r0);
    if (f) {
#ifdef _WIN32
        if (_fseeki64(f, (int64_t)(int32_t)r1, (int)r2) == 0) {
            return (uint32_t)_ftelli64(f);
        }
#else
        if (fseek(f, (long)r1, (int)r2) == 0) {
            return (uint32_t)ftell(f);
        }
#endif
    }
    return (uint32_t)-1;
}

uint32_t wrap_stat(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0 || !r1) return (uint32_t)-1;
    const char *raw_path = (const char*)G_PTR(r0);
    char path[PATH_MAX];
    sanitize_path(path, raw_path, sizeof(path));
    const char *font = android_is_font_file(raw_path) ? android_font_host_path() : NULL;
    if (font) snprintf(path, sizeof(path), "%s", font);

    if (is_nomedia_path(path, raw_path)) {
        return (uint32_t)-1;
    }
    if (is_temp_vfs_path(path, raw_path)) {
        size_t fsize = 0;
        if (mem_vfs_stat_path(path, &fsize) || mem_vfs_stat_path(raw_path, &fsize)) {
            fill_stat32(G_PTR(r1), (int64_t)fsize, 0100666);
            return 0;
        }
    }

    struct __stat64 st;
    if (_stat64(path, &st) == 0 || _stat64(raw_path, &st) == 0) {
        fill_stat32(G_PTR(r1), st.st_size, (uint32_t)st.st_mode);
        return 0;
    }
    if (path_is_stk(path) || path_is_stk(raw_path)) {
        FILE *sf = stk_ensure_open();
        if (sf) {
            int fd = _fileno(sf);
            if (_fstat64(fd, &st) == 0) {
                fill_stat32(G_PTR(r1), st.st_size, (uint32_t)st.st_mode);
                return 0;
            }
        }
    }
    if (!is_asset_path(path, raw_path) && !is_optional_config(path, raw_path)) {
        static int s_stat_fail_cnt = 0;
        if (s_stat_fail_cnt++ < 30) {
            fprintf(stderr, "[TRANSLATOR FILE_NOT_FOUND] stat failed: '%s' (sanitized: '%s')\n", raw_path, path);
        }
    }
    return (uint32_t)-1;
}

uint32_t wrap_fstat(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r1) return (uint32_t)-1;
    if (is_mem_vfd(r0)) {
        size_t fsize = mem_vfs_size(r0);
        fill_stat32(G_PTR(r1), (int64_t)fsize, 0100666);
        return 0;
    }
    if (is_stk_vfd(r0)) {
        FILE *sf = stk_ensure_open();
        if (sf) {
            int fd = _fileno(sf);
            struct __stat64 st;
            if (_fstat64(fd, &st) == 0) {
                fill_stat32(G_PTR(r1), st.st_size, (uint32_t)st.st_mode);
                return 0;
            }
        }
        return (uint32_t)-1;
    }
    FILE *f = get_fd(img, r0);
    if (f) {
        int fd = _fileno(f);
        struct __stat64 st;
        if (_fstat64(fd, &st) == 0) {
            fill_stat32(G_PTR(r1), st.st_size, (uint32_t)st.st_mode);
            return 0;
        }
    }
    return (uint32_t)-1;
}

uint32_t wrap_access(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0) return (uint32_t)-1;
    const char *raw_path = (const char*)G_PTR(r0);
    char path[PATH_MAX];
    sanitize_path(path, raw_path, sizeof(path));

    if (is_nomedia_path(path, raw_path)) {
        return (uint32_t)-1;
    }
    if (is_temp_vfs_path(path, raw_path)) {
        size_t fsize = 0;
        if (mem_vfs_stat_path(path, &fsize) || mem_vfs_stat_path(raw_path, &fsize)) {
            return 0;
        }
    }

    int res = _access(path, r1);
    if (res != 0) {
        res = _access(raw_path, r1);
    }
    if (res != 0) {
        if (!is_asset_path(path, raw_path) && !is_optional_config(path, raw_path)) {
            static int s_acc_fail_cnt = 0;
            if (s_acc_fail_cnt++ < 30) {
                fprintf(stderr, "[TRANSLATOR FILE_NOT_FOUND] access failed: '%s' (sanitized: '%s')\n", raw_path, path);
            }
        }
    }
    return res;
}

uint32_t wrap_unlink(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0) return (uint32_t)-1;
    const char *raw_path = (const char*)G_PTR(r0);
    char path[PATH_MAX];
    sanitize_path(path, raw_path, sizeof(path));

    if (is_nomedia_path(path, raw_path)) {
        return 0;
    }
    if (is_temp_vfs_path(path, raw_path)) {
        mem_vfs_delete(path);
        mem_vfs_delete(raw_path);
        return 0;
    }
    return remove(path);
}

uint32_t wrap_mkdir(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0) return (uint32_t)-1;
    char path[PATH_MAX];
    sanitize_path(path, (const char*)G_PTR(r0), sizeof(path));
    return _mkdir(path);
}

uint32_t wrap_rmdir(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0) return (uint32_t)-1;
    char path[PATH_MAX];
    sanitize_path(path, (const char*)G_PTR(r0), sizeof(path));
    return _rmdir(path);
}

uint32_t wrap_getcwd(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (r0) {
        strncpy((char*)G_PTR(r0), g_root_dir, r1);
        return r0;
    }
    return 0;
}

/* Directory operations */
#define MAX_OPEN_DIRS 32
static DIR *g_dir_table[MAX_OPEN_DIRS];

uint32_t wrap_opendir(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0) return 0;
    const char *raw_path = (const char*)G_PTR(r0);
    char path[PATH_MAX];
    sanitize_path(path, raw_path, sizeof(path));
    DIR *d = opendir(path);
    if (!d) d = opendir(raw_path);
    if (!d) return 0;
    for (uint32_t i = 1; i < MAX_OPEN_DIRS; ++i) {
        if (!g_dir_table[i]) {
            g_dir_table[i] = d;
            return i;
        }
    }
    closedir(d);
    return 0;
}

uint32_t wrap_closedir(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (r0 > 0 && r0 < MAX_OPEN_DIRS && g_dir_table[r0]) {
        closedir(g_dir_table[r0]);
        g_dir_table[r0] = NULL;
    }
    return 0;
}

uint32_t wrap_readdir(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (r0 == 0 || r0 >= MAX_OPEN_DIRS || !g_dir_table[r0]) return 0;
    struct dirent *de = readdir(g_dir_table[r0]);
    if (!de) return 0;
    _Static_assert(280 <= GUEST_DIRENT_SIZE, "struct dirent does not fit its guest slot");
    uint32_t addr = GUEST_DIRENT_ADDR;
    uint8_t *slot = img->mem + addr;
    memset(slot, 0, 280);
    *(uint16_t*)(slot + 16) = 280;
    *(uint8_t*)(slot + 18) = 0; /* DT_UNKNOWN */
    memcpy(slot + 19, de->d_name, strnlen(de->d_name, 255)); /* the slot was zeroed */
    return addr;
}

uint32_t wrap_rewinddir(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (r0 > 0 && r0 < MAX_OPEN_DIRS && g_dir_table[r0]) {
        rewinddir(g_dir_table[r0]);
    }
    return 0;
}

static uint8_t *g_img_mem_scandir = NULL;

static int scandir_alphasort_comparator(const void *a, const void *b) {
    uint32_t addr_a = *(const uint32_t *)a;
    uint32_t addr_b = *(const uint32_t *)b;
    if (!g_img_mem_scandir || !addr_a || !addr_b) return 0;
    const char *na = (const char *)(g_img_mem_scandir + addr_a + 19);
    const char *nb = (const char *)(g_img_mem_scandir + addr_b + 19);
    return strcoll(na, nb);
}

uint32_t wrap_alphasort(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0 || !r1) return 0;
    uint32_t addr_a = *(uint32_t*)G_PTR(r0);
    uint32_t addr_b = *(uint32_t*)G_PTR(r1);
    if (!addr_a || !addr_b) return 0;
    const char *na = (const char*)(img->mem + addr_a + 19);
    const char *nb = (const char*)(img->mem + addr_b + 19);
    return (uint32_t)strcoll(na, nb);
}

/* A guest struct dirent (280 bytes); 0 if the guest heap is full */
static uint32_t guest_dirent(elf32_image_t *img, const char *name, uint8_t type) {
    uint32_t entry_addr = guest_malloc(img, 280, g_guest_lr);
    if (!entry_addr) return 0;
    uint8_t *slot = img->mem + entry_addr;
    memset(slot, 0, 280);
    *(uint64_t*)(slot + 0) = 1;     // d_ino
    *(int64_t*)(slot + 8) = 0;      // d_off
    *(uint16_t*)(slot + 16) = 280;  // d_reclen
    *(uint8_t*)(slot + 18) = type;  // d_type
    memcpy(slot + 19, name, strnlen(name, 255)); /* the slot was zeroed */
    return entry_addr;
}

/* Hands the guest its array of entry pointers, as scandir returns it */
static uint32_t guest_namelist(elf32_image_t *img, uint32_t namelist_out, const uint32_t *entries, uint32_t count) {
    uint32_t list_size = (count > 0 ? count : 1) * sizeof(uint32_t);
    uint32_t list_addr = guest_malloc(img, list_size, g_guest_lr);
    if (list_addr && count > 0) {
        memcpy(img->mem + list_addr, entries, count * sizeof(uint32_t));
    }
    if (namelist_out) {
        *(uint32_t*)(img->mem + namelist_out) = list_addr;
    }
    return count;
}

uint32_t wrap_scandir(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0) {
        if (r1) *(uint32_t*)G_PTR(r1) = 0;
        return (uint32_t)-1;
    }
    const char *raw_path = (const char*)G_PTR(r0);
    char path[PATH_MAX];
    sanitize_path(path, raw_path, sizeof(path));

    /* The engine lists Android's font folder to find the font it draws Chinese with */
    if (android_is_font_dir(raw_path) && android_font_host_path()) {
        uint32_t entry = guest_dirent(img, ANDROID_FONT_NAME, 8 /* DT_REG */);
        return guest_namelist(img, r1, &entry, entry ? 1 : 0);
    }

    DIR *d = opendir(path);
    if (!d) d = opendir(raw_path);
    if (!d) {
        if (s_libc_debug_mode) {
            fprintf(stderr, "[TRANSLATOR FILE_NOT_FOUND] scandir could not open '%s' (sanitized: '%s')\n", raw_path, path);
        }
        if (r1) *(uint32_t*)G_PTR(r1) = 0;
        return (uint32_t)-1;
    }

    if (s_libc_debug_mode) {
        fprintf(stderr, "[TRANSLATOR LIBC] scandir scanning '%s' (sanitized: '%s')\n", raw_path, path);
    }

    uint32_t cap = 64;
    uint32_t count = 0;
    uint32_t *entries = (uint32_t*)malloc(cap * sizeof(uint32_t));

    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (!de->d_name[0]) continue;

        // Determine file type
        char full_entry_path[1024];
        snprintf(full_entry_path, sizeof(full_entry_path), "%s/%s", path, de->d_name);
        struct __stat64 st;
        uint8_t dtype = 0; // DT_UNKNOWN
        if (_stat64(full_entry_path, &st) == 0) {
            if (st.st_mode & _S_IFDIR) dtype = 4; // DT_DIR
            else if (st.st_mode & _S_IFREG) dtype = 8; // DT_REG
        }
        uint32_t entry_addr = guest_dirent(img, de->d_name, dtype);
        if (!entry_addr) break;

        if (count >= cap) {
            cap *= 2;
            entries = (uint32_t*)realloc(entries, cap * sizeof(uint32_t));
        }
        entries[count++] = entry_addr;
    }
    closedir(d);

    // Sort if comparator was requested
    if (count > 0 && r3 != 0) {
        g_img_mem_scandir = img->mem;
        qsort(entries, count, sizeof(uint32_t), scandir_alphasort_comparator);
    }

    guest_namelist(img, r1, entries, count);
    free(entries);

    if (s_libc_debug_mode) {
        fprintf(stderr, "[TRANSLATOR LIBC] scandir completed '%s': found %u entries\n", path, count);
    }
    return count;
}
