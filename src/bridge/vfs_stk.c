#include "libc_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char g_root_dir[PATH_MAX] = ".";

void bridge_libc_set_root_dir(const char *path) {
    strncpy(g_root_dir, path, sizeof(g_root_dir) - 1);
#ifdef _WIN32
    _setmaxstdio(2048);
#endif
    stk_slots_init();
    mem_vfs_init();
}

/* File I/O */
static FILE *g_file_table[MAX_OPEN_FILES];

/* -----------------------------------------------------------------------
 * Virtual STK handle system
 *
 * The engine opens S3DMain.stk thousands of times (once per asset load)
 * and never calls fclose on those handles. On real Android/Vita the OS
 * recycles file descriptors, so this is fine. On our bridge the flat
 * table fills permanently and the game crashes.
 *
 * Solution: intercept every fopen for a path ending in "S3DMain.stk".
 * We keep ONE real FILE* open persistently (g_stk_file). For each
 * virtual open we allocate a slot in g_stk_slots[] and return a handle
 * in the range [STK_VFD_BASE, STK_VFD_BASE+MAX_STK_SLOTS). Each slot
 * remembers its own seek position. fread/fseek/ftell/fclose on a virtual
 * handle use the shared FILE* with positional seek, never closing it.
 * ----------------------------------------------------------------------- */

FILE    *g_stk_file = NULL;
char     g_stk_path[512] = {0};  /* remembered so we can reopen on demand */
int64_t  g_stk_pos[MAX_STK_SLOTS];   /* -1 = slot free */
static uint32_t g_stk_vfd_alloc = 0;        /* telemetry: total virtual opens */

/* Ensure g_stk_file is open; reopen from g_stk_path if needed. */
FILE *stk_ensure_open(void) {
    if (g_stk_file) return g_stk_file;
    if (g_stk_path[0]) {
        g_stk_file = fopen(g_stk_path, "rb");
        if (g_stk_file)
            fprintf(stderr, "[+] stk_ensure_open: reopened %s\n", g_stk_path);
        else
            fprintf(stderr, "[-] stk_ensure_open: FAILED to reopen %s\n", g_stk_path);
    }
    return g_stk_file;
}

void stk_slots_init(void) {
    for (int i = 0; i < MAX_STK_SLOTS; ++i) g_stk_pos[i] = -1;
}

int is_stk_vfd(uint32_t fd) {
    return fd >= STK_VFD_BASE && fd < STK_VFD_BASE + MAX_STK_SLOTS;
}

int stk_slot(uint32_t fd) {
    return (int)(fd - STK_VFD_BASE);
}

/* Open a new virtual STK handle; returns the virtual FD.
 * If all slots are in use, evict the slot after the last-evicted one
 * (round-robin). This is safe because the engine never re-uses a handle
 * after the matching fopen/fread/fclose sequence; any evicted slot will
 * have already finished its read pass. */
uint32_t stk_vfd_open(void) {
    /* Search for an available inactive slot */
    for (int i = 0; i < MAX_STK_SLOTS; ++i) {
        if (g_stk_pos[i] == -1) {
            g_stk_pos[i] = 0;
            g_stk_vfd_alloc++;
            return STK_VFD_BASE + (uint32_t)i;
        }
    }
    /* Evict next slot in round-robin order when table is fully saturated */
    static int s_evict_next = 0;
    static uint32_t s_stk_evict_count = 0;
    int slot = s_evict_next;
    s_evict_next = (s_evict_next + 1) % MAX_STK_SLOTS;
    s_stk_evict_count++;
    if (s_stk_evict_count <= 10 || (s_stk_evict_count % 100 == 0)) {
        fprintf(stderr, "[!] WARNING: STK virtual-FD table exhausted (MAX_STK_SLOTS=%d)! Evicting slot %d (total evictions=%u)\n",
                MAX_STK_SLOTS, slot, s_stk_evict_count);
    }
    g_stk_pos[slot] = 0;
    g_stk_vfd_alloc++;
    return STK_VFD_BASE + (uint32_t)slot;
}

/* -----------------------------------------------------------------------
 * In-memory Virtual File System (VFS) for temporary files (~temp*.xkv, etc.)
 *
 * During startup and shop initialization (aiStoreAndInv), the game decrypts
 * XML store definitions into "~tempgd!ms!k!gr!c!m!gff!crs.xkv" (offers) and
 * "~tempgd!ms!k!gr!c!m!n!g!q.xkv" (weapon catalog), writes them via fopen,
 * parses them via xml.parseFile, and neglects to delete them from disk.
 *
 * In addition, the engine attempts to create "./.nomedia" (Android media scanner
 * exclusion file, completely useless on Windows).
 *
 * We virtualize both:
 * 1) Any path containing ".nomedia" is directed to the system null device
 *    ("nul" on Windows) so 0 files are written to disk.
 * 2) Any temporary XML file (~temp*.xkv) is captured into an in-memory VFS
 *    buffer in RAM. The XML parser reads it directly from memory without
 *    ever touching the physical hard drive.
 * ----------------------------------------------------------------------- */
#define MAX_MEM_FILES  16

typedef struct {
    char name[128];
    uint8_t *data;
    size_t size;
    size_t capacity;
} mem_vfs_file_t;

typedef struct {
    int file_idx;    /* index in s_mem_vfs_files, -1 if closed */
    size_t pos;      /* current cursor offset */
    int is_write;    /* 1 if opened for write */
} mem_vfs_slot_t;

static mem_vfs_file_t s_mem_vfs_files[MAX_MEM_FILES];
static mem_vfs_slot_t s_mem_vfs_slots[MAX_MEM_VFDS];

void mem_vfs_init(void) {
    for (int i = 0; i < MAX_MEM_VFDS; ++i) {
        s_mem_vfs_slots[i].file_idx = -1;
        s_mem_vfs_slots[i].pos = 0;
        s_mem_vfs_slots[i].is_write = 0;
    }
}

void bridge_libc_cleanup_mem_vfs(void) {
    for (int i = 0; i < MAX_MEM_FILES; ++i) {
        if (s_mem_vfs_files[i].data) {
            free(s_mem_vfs_files[i].data);
            s_mem_vfs_files[i].data = NULL;
        }
        s_mem_vfs_files[i].size = 0;
        s_mem_vfs_files[i].capacity = 0;
        s_mem_vfs_files[i].name[0] = '\0';
    }
    mem_vfs_init();
}

int is_mem_vfd(uint32_t fd) {
    return (fd >= MEM_VFD_BASE && fd < MEM_VFD_BASE + MAX_MEM_VFDS);
}

static const char *get_path_basename(const char *path) {
    if (!path) return "";
    const char *p1 = strrchr(path, '/');
    const char *p2 = strrchr(path, '\\');
    const char *base = p1 > p2 ? p1 : p2;
    return base ? base + 1 : path;
}

int is_nomedia_path(const char *path, const char *raw_path) {
    if (path && (strstr(path, ".nomedia") || strstr(path, "nomedia"))) return 1;
    if (raw_path && (strstr(raw_path, ".nomedia") || strstr(raw_path, "nomedia"))) return 1;
    return 0;
}

int is_temp_vfs_path(const char *path, const char *raw_path) {
    if (path && (strstr(path, "~temp") || strstr(path, ".xkv"))) return 1;
    if (raw_path && (strstr(raw_path, "~temp") || strstr(raw_path, ".xkv"))) return 1;
    return 0;
}

FILE *open_null_device(const char *mode) {
#ifdef _WIN32
    return fopen("nul", mode);
#else
    return fopen("/dev/null", mode);
#endif
}

uint32_t mem_vfs_open(const char *path, const char *mode) {
    if (!path || !mode) return 0;
    const char *base = get_path_basename(path);
    int is_write = (strchr(mode, 'w') != NULL || strchr(mode, 'a') != NULL);

    int f_idx = -1;
    for (int i = 0; i < MAX_MEM_FILES; ++i) {
        if (s_mem_vfs_files[i].name[0] && strcmp(s_mem_vfs_files[i].name, base) == 0) {
            f_idx = i;
            break;
        }
    }

    if (is_write) {
        if (f_idx == -1) {
            for (int i = 0; i < MAX_MEM_FILES; ++i) {
                if (!s_mem_vfs_files[i].name[0]) {
                    f_idx = i;
                    strncpy(s_mem_vfs_files[i].name, base, sizeof(s_mem_vfs_files[i].name) - 1);
                    break;
                }
            }
        }
        if (f_idx == -1) {
            f_idx = 0;
            strncpy(s_mem_vfs_files[0].name, base, sizeof(s_mem_vfs_files[0].name) - 1);
        }
        s_mem_vfs_files[f_idx].size = 0;
    } else {
        if (f_idx == -1) return 0; /* File does not exist for reading */
    }

    for (int h = 0; h < MAX_MEM_VFDS; ++h) {
        if (s_mem_vfs_slots[h].file_idx == -1) {
            s_mem_vfs_slots[h].file_idx = f_idx;
            s_mem_vfs_slots[h].pos = 0;
            s_mem_vfs_slots[h].is_write = is_write;
            return MEM_VFD_BASE + (uint32_t)h;
        }
    }
    return 0;
}

void mem_vfs_close(uint32_t fd) {
    if (!is_mem_vfd(fd)) return;
    int h = (int)(fd - MEM_VFD_BASE);
    s_mem_vfs_slots[h].file_idx = -1;
    s_mem_vfs_slots[h].pos = 0;
}

size_t mem_vfs_write(uint32_t fd, const void *src, size_t size) {
    if (!is_mem_vfd(fd) || !src || size == 0) return 0;
    int h = (int)(fd - MEM_VFD_BASE);
    int f_idx = s_mem_vfs_slots[h].file_idx;
    if (f_idx < 0 || f_idx >= MAX_MEM_FILES) return 0;

    mem_vfs_file_t *file = &s_mem_vfs_files[f_idx];
    size_t needed = s_mem_vfs_slots[h].pos + size;
    if (needed > file->capacity) {
        size_t new_cap = file->capacity ? file->capacity * 2 : 16384;
        while (new_cap < needed) new_cap *= 2;
        uint8_t *new_data = (uint8_t*)realloc(file->data, new_cap);
        if (!new_data) return 0;
        file->data = new_data;
        file->capacity = new_cap;
    }

    memcpy(file->data + s_mem_vfs_slots[h].pos, src, size);
    s_mem_vfs_slots[h].pos += size;
    if (s_mem_vfs_slots[h].pos > file->size) {
        file->size = s_mem_vfs_slots[h].pos;
    }
    return size;
}

size_t mem_vfs_read(uint32_t fd, void *dst, size_t size) {
    if (!is_mem_vfd(fd) || !dst || size == 0) return 0;
    int h = (int)(fd - MEM_VFD_BASE);
    int f_idx = s_mem_vfs_slots[h].file_idx;
    if (f_idx < 0 || f_idx >= MAX_MEM_FILES) return 0;

    mem_vfs_file_t *file = &s_mem_vfs_files[f_idx];
    if (s_mem_vfs_slots[h].pos >= file->size) return 0;

    size_t avail = file->size - s_mem_vfs_slots[h].pos;
    if (size > avail) size = avail;
    memcpy(dst, file->data + s_mem_vfs_slots[h].pos, size);
    s_mem_vfs_slots[h].pos += size;
    return size;
}

int mem_vfs_seek(uint32_t fd, int64_t offset, int whence) {
    if (!is_mem_vfd(fd)) return -1;
    int h = (int)(fd - MEM_VFD_BASE);
    int f_idx = s_mem_vfs_slots[h].file_idx;
    if (f_idx < 0 || f_idx >= MAX_MEM_FILES) return -1;

    mem_vfs_file_t *file = &s_mem_vfs_files[f_idx];
    int64_t base = 0;
    if (whence == SEEK_SET) base = 0;
    else if (whence == SEEK_CUR) base = (int64_t)s_mem_vfs_slots[h].pos;
    else if (whence == SEEK_END) base = (int64_t)file->size;
    else return -1;

    int64_t new_pos = base + offset;
    if (new_pos < 0) new_pos = 0;
    if ((size_t)new_pos > file->size) new_pos = file->size;
    s_mem_vfs_slots[h].pos = (size_t)new_pos;
    return 0;
}

int64_t mem_vfs_tell(uint32_t fd) {
    if (!is_mem_vfd(fd)) return -1;
    int h = (int)(fd - MEM_VFD_BASE);
    return (int64_t)s_mem_vfs_slots[h].pos;
}

int mem_vfs_getc(uint32_t fd) {
    uint8_t c;
    if (mem_vfs_read(fd, &c, 1) == 1) return (int)c;
    return -1;
}

int mem_vfs_putc(uint32_t fd, int c) {
    uint8_t ch = (uint8_t)c;
    if (mem_vfs_write(fd, &ch, 1) == 1) return (int)ch;
    return -1;
}

char *mem_vfs_gets(uint32_t fd, char *buf, int max_len) {
    if (max_len <= 1 || !buf) return NULL;
    int i = 0;
    while (i < max_len - 1) {
        int c = mem_vfs_getc(fd);
        if (c < 0) {
            if (i == 0) return NULL;
            break;
        }
        buf[i++] = (char)c;
        if (c == '\n') break;
    }
    buf[i] = '\0';
    return buf;
}

int mem_vfs_puts(uint32_t fd, const char *str) {
    if (!str) return -1;
    size_t len = strlen(str);
    return (mem_vfs_write(fd, str, len) == len) ? 0 : -1;
}

size_t mem_vfs_size(uint32_t fd) {
    if (!is_mem_vfd(fd)) return 0;
    int h = (int)(fd - MEM_VFD_BASE);
    int f_idx = s_mem_vfs_slots[h].file_idx;
    if (f_idx >= 0 && f_idx < MAX_MEM_FILES) {
        return s_mem_vfs_files[f_idx].size;
    }
    return 0;
}

int mem_vfs_stat_path(const char *path, size_t *out_size) {
    if (!path) return 0;
    const char *base = get_path_basename(path);
    for (int i = 0; i < MAX_MEM_FILES; ++i) {
        if (s_mem_vfs_files[i].name[0] && strcmp(s_mem_vfs_files[i].name, base) == 0) {
            if (out_size) *out_size = s_mem_vfs_files[i].size;
            return 1;
        }
    }
    return 0;
}

void mem_vfs_delete(const char *path) {
    if (!path) return;
    const char *base = get_path_basename(path);
    for (int i = 0; i < MAX_MEM_FILES; ++i) {
        if (s_mem_vfs_files[i].name[0] && strcmp(s_mem_vfs_files[i].name, base) == 0) {
            if (s_mem_vfs_files[i].data) {
                free(s_mem_vfs_files[i].data);
                s_mem_vfs_files[i].data = NULL;
            }
            s_mem_vfs_files[i].size = 0;
            s_mem_vfs_files[i].capacity = 0;
            s_mem_vfs_files[i].name[0] = '\0';
            break;
        }
    }
}

/* --------------------------
 * Real FD table helpers
 * -------------------------- */
uint32_t alloc_fd(FILE *f) {
    for (uint32_t i = 3; i < MAX_OPEN_FILES; ++i) {
        if (!g_file_table[i]) {
            g_file_table[i] = f;
            return i;
        }
    }
    fprintf(stderr, "[-] alloc_fd: file table exhausted! (MAX_OPEN_FILES=%d)\n", MAX_OPEN_FILES);
    return 0;
}

FILE *get_fd(elf32_image_t *img, uint32_t fd) {
    if (fd == 0) return stdin;
    if (fd == 1) return stdout;
    if (fd == 2) return stderr;
    if (fd >= 3 && fd < MAX_OPEN_FILES) return g_file_table[fd];

    if (img && fd < img->mem_size) {
        for (uint32_t i = 0; i < img->data_import_count; ++i) {
            if (strcmp(img->data_import_names[i], "__sF") == 0) {
                uint32_t sf_addr = img->data_import_addrs[i];
                if (fd >= sf_addr && fd < sf_addr + 3 * 96) {
                    uint32_t s = (fd - sf_addr) / 96;
                    if (s == 0) return stdin;
                    if (s == 1) return stdout;
                    if (s == 2) return stderr;
                }
            } else if (strcmp(img->data_import_names[i], "stderr") == 0 && fd == img->data_import_addrs[i]) {
                return stderr;
            } else if (strcmp(img->data_import_names[i], "stdout") == 0 && fd == img->data_import_addrs[i]) {
                return stdout;
            } else if (strcmp(img->data_import_names[i], "stdin") == 0 && fd == img->data_import_addrs[i]) {
                return stdin;
            }
        }
    }
    return NULL;
}

void free_fd(uint32_t fd) {
    if (fd >= 3 && fd < MAX_OPEN_FILES) g_file_table[fd] = NULL;
}

void sanitize_path(char *dst, const char *src, size_t max_len) {
    if (!src) { dst[0] = '\0'; return; }
    const char *p = src;
    if (strncmp(p, "file://", 7) == 0) p += 7;
    else if (strncmp(p, "file:", 5) == 0) p += 5;

    if (strstr(p, "pop2/")) p = strstr(p, "pop2/") + 5;
    else if (strstr(p, "pop2\\")) p = strstr(p, "pop2\\") + 5;
    else if (strstr(p, "files/")) p = strstr(p, "files/") + 6;

    while (p[0] == '.' && (p[1] == '/' || p[1] == '\\')) {
        p += 2;
    }
    while (*p == '/' || *p == '\\') p++;

    snprintf(dst, max_len, "%s/%s", g_root_dir, p);
    for (char *c = dst; *c; ++c) {
        if (*c == '/') *c = '\\';
    }
}

void fill_stat32(void *dst, int64_t size, uint32_t mode) {
    memset(dst, 0, 128);
    uint32_t size32 = (uint32_t)size;
    uint32_t blksize = 4096;
    uint32_t blocks = (uint32_t)((size + 511) / 512);

    memcpy((uint8_t*)dst + 16, &mode, 4);       /* st_mode */
    memcpy((uint8_t*)dst + 44, &size32, 4);     /* st_size (packed 32-bit offset 44 / 0x2C) */
    memcpy((uint8_t*)dst + 48, &size, 8);       /* st_size (AAPCS 64-bit aligned offset 48 / 0x30) */
    memcpy((uint8_t*)dst + 56, &blksize, 4);    /* st_blksize */
    memcpy((uint8_t*)dst + 60, &blocks, 4);     /* st_blocks */
}

/* Helper: check if a path refers to S3DMain.stk */
int path_is_stk(const char *path) {
    if (!path) return 0;
    /* Use case-insensitive substring search - handles any prefix/separator */
    const char *p = path;
    while (*p) {
        if ((p[0]=='S'||p[0]=='s') &&
            (p[1]=='3') &&
            (p[2]=='D'||p[2]=='d') &&
            (p[3]=='M'||p[3]=='m') &&
            (p[4]=='a'||p[4]=='A') &&
            (p[5]=='i'||p[5]=='I') &&
            (p[6]=='n'||p[6]=='N') &&
            (p[7]=='.') &&
            (p[8]=='s'||p[8]=='S') &&
            (p[9]=='t'||p[9]=='T') &&
            (p[10]=='k'||p[10]=='K') &&
            (p[11]=='\0'||p[11]=='/'||p[11]=='\\'||p[11]=='?'))
            return 1;
        p++;
    }
    return 0;
}

static FILE *try_open_candidate(const char *candidate, const char *mode) {
    if (!candidate || !candidate[0]) return NULL;
    return fopen(candidate, mode);
}

/* Check if a loose file exists directly on disk to serve as an override.
 * Checks sanitized path first, then raw path if distinct. */
FILE *fopen_loose_override(const char *path, const char *raw_path, const char *mode) {
    FILE *f = try_open_candidate(path, mode);
    if (!f && raw_path && strcmp(path, raw_path) != 0) {
        f = try_open_candidate(raw_path, mode);
    }
    return f;
}

/* Helper: check if a path refers to an optional configuration file that
 * the engine attempts to load but defaults gracefully if absent. */
bool is_optional_config(const char *path, const char *raw) {
    if (!path && !raw) return false;
    const char *check_paths[2] = { path, raw };
    for (int i = 0; i < 2; ++i) {
        const char *p = check_paths[i];
        if (!p || !p[0]) continue;
        if (strstr(p, "S3DClient.cfg") || strstr(p, "s3dclient.cfg")) return true;
    }
    return false;
}

/* Helper: check if a path refers to a game asset whose primary home is S3DMain.stk.
 * In ShiVa3D, S3DMain.stk is the primary container for all models, textures,
 * animations, audio, scenes, and shaders. When the engine probes for a loose
 * asset override and none exists on disk, returning NULL immediately instructs
 * the engine to load the asset from S3DMain.stk without error. */
bool is_asset_path(const char *path, const char *raw) {
    if (!path && !raw) return false;
    const char *check_paths[2] = { path, raw };
    for (int i = 0; i < 2; ++i) {
        const char *p = check_paths[i];
        if (!p || !p[0]) continue;

        /* Check known asset / cache directories */
        if (strstr(p, "Resources") || strstr(p, "resources") ||
            strstr(p, "Textures")  || strstr(p, "textures")  ||
            strstr(p, "Models")    || strstr(p, "models")    ||
            strstr(p, "Sounds")    || strstr(p, "sounds")    ||
            strstr(p, "Scenes")    || strstr(p, "scenes")    ||
            strstr(p, "Shaders")   || strstr(p, "shaders")   ||
            strstr(p, "Musics")    || strstr(p, "musics")    ||
            strstr(p, "Fonts")     || strstr(p, "fonts")     ||
            strstr(p, "Particles") || strstr(p, "particles") ||
            strstr(p, "Materials") || strstr(p, "materials") ||
            strstr(p, "Animations")|| strstr(p, "animations")||
            strstr(p, "Cache")     || strstr(p, "cache")) {
            return true;
        }

        /* Check known asset extensions (stripping query string if present) */
        const char *dot = strrchr(p, '.');
        if (dot) {
            char ext[16];
            size_t elen = 0;
            while (dot[elen] && dot[elen] != '?' && dot[elen] != '/' && dot[elen] != '\\' && elen < sizeof(ext) - 1) {
                ext[elen] = dot[elen];
                elen++;
            }
            ext[elen] = '\0';
#ifdef _WIN32
            #define EXT_MATCH(s) (_stricmp(ext, s) == 0)
#else
            #define EXT_MATCH(s) (strcasecmp(ext, s) == 0)
#endif
            if (EXT_MATCH(".etc") || EXT_MATCH(".ddz") || EXT_MATCH(".dds") ||
                EXT_MATCH(".pvr") || EXT_MATCH(".png") || EXT_MATCH(".tga") ||
                EXT_MATCH(".jpg") || EXT_MATCH(".jpeg")|| EXT_MATCH(".bmp") ||
                EXT_MATCH(".mdo") || EXT_MATCH(".ani") || EXT_MATCH(".wav") ||
                EXT_MATCH(".mp3") || EXT_MATCH(".ogg") || EXT_MATCH(".sho") ||
                EXT_MATCH(".fxo") || EXT_MATCH(".scn") || EXT_MATCH(".stk") ||
                EXT_MATCH(".s01") || EXT_MATCH(".s02") || EXT_MATCH(".s03")) {
#undef EXT_MATCH
                return true;
            }
#undef EXT_MATCH
        }
    }
    return false;
}

