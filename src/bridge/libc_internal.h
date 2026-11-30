#ifndef LIBC_INTERNAL_H
#define LIBC_INTERNAL_H
/* Private interface shared by the libc bridge modules (not used outside src/bridge). */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>
#include "bridge_libc.h"

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <direct.h>
#include <fcntl.h>
#undef PATH_MAX
#define PATH_MAX 260
#else
#include <limits.h>
#include <unistd.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define G_PTR(addr) (((addr) && (uint32_t)(addr) < img->mem_size) ? (img->mem + (addr)) : NULL)
#define READ_STACK(idx) (*(uint32_t*)(img->mem + sp + (idx) * 4))

/* guest_context.c */
extern int s_libc_debug_mode;
extern uint32_t g_ctx_scene, g_ctx_game, g_ctx_ce_state, g_ctx_frame;

/* guest_heap.c */
uint32_t guest_malloc(elf32_image_t *img, uint32_t size, uint32_t caller_lr);
uint32_t guest_free(elf32_image_t *img, uint32_t addr);
uint32_t guest_realloc(elf32_image_t *img, uint32_t addr, uint32_t new_size, uint32_t caller_lr);
uint32_t guest_calloc(elf32_image_t *img, uint32_t num, uint32_t size, uint32_t caller_lr);
uint32_t guest_memalign(elf32_image_t *img, uint32_t alignment, uint32_t size, uint32_t caller_lr);

/* vfs_stk.c: guest file handles. Small values index real FILE*s; two ranges are virtual. */
#define MAX_OPEN_FILES 2048
#define MAX_STK_SLOTS  65536
#define STK_VFD_BASE   0x10000u
#define MEM_VFD_BASE   0x20000u
#define MAX_MEM_VFDS   64

extern char g_root_dir[PATH_MAX];
extern FILE *g_stk_file;
extern char g_stk_path[512];
extern int64_t g_stk_pos[MAX_STK_SLOTS];

void stk_slots_init(void);
FILE *stk_ensure_open(void);
int is_stk_vfd(uint32_t fd);
int stk_slot(uint32_t fd);
uint32_t stk_vfd_open(void);

void mem_vfs_init(void);
int is_mem_vfd(uint32_t fd);
uint32_t mem_vfs_open(const char *path, const char *mode);
void mem_vfs_close(uint32_t fd);
size_t mem_vfs_write(uint32_t fd, const void *src, size_t size);
size_t mem_vfs_read(uint32_t fd, void *dst, size_t size);
int mem_vfs_seek(uint32_t fd, int64_t offset, int whence);
int64_t mem_vfs_tell(uint32_t fd);
int mem_vfs_getc(uint32_t fd);
int mem_vfs_putc(uint32_t fd, int c);
char *mem_vfs_gets(uint32_t fd, char *buf, int max_len);
int mem_vfs_puts(uint32_t fd, const char *str);
size_t mem_vfs_size(uint32_t fd);
int mem_vfs_stat_path(const char *path, size_t *out_size);
void mem_vfs_delete(const char *path);

uint32_t alloc_fd(FILE *f);
FILE *get_fd(elf32_image_t *img, uint32_t fd);
void free_fd(uint32_t fd);

void sanitize_path(char *dst, const char *src, size_t max_len);
void fill_stat32(void *dst, int64_t size, uint32_t mode);
int is_nomedia_path(const char *path, const char *raw_path);
int is_temp_vfs_path(const char *path, const char *raw_path);
FILE *open_null_device(const char *mode);
int path_is_stk(const char *path);
FILE *fopen_loose_override(const char *path, const char *raw_path, const char *mode);
bool is_optional_config(const char *path, const char *raw);
bool is_asset_path(const char *path, const char *raw);

/* Host handlers implemented outside bridge_libc.c (bound by name in its dispatch table) */
uint32_t wrap_malloc(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_calloc(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_realloc(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_free(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_memalign(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_dlmalloc_usable_size(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_mmap(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_munmap(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_memcpy(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_memmove(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_memset(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_memcmp(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_memchr(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_memrchr(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_memmem(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strlen(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strcmp(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strncmp(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strcpy(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strncpy(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strcat(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strncat(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strlcat(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strstr(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strchr(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strrchr(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strcspn(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strdup(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strcasecmp(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strncasecmp(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strtol(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strtoul(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strtod(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_atoi(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_atol(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_basename(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strerror(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strerror_r(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_strtok_r(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_tolower(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_toupper(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_isalnum(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_isalpha(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_isdigit(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_isspace(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_isxdigit(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_ispunct(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_isupper(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_islower(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_iscntrl(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fopen(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fclose(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fread(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fwrite(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fseek(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_ftell(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fflush(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fgetc(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fputc(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fgets(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fputs(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_ungetc(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_ferror(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_setvbuf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_open(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_close(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_read(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_write(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_lseek(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_stat(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fstat(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_access(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_unlink(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_mkdir(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_rmdir(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_getcwd(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_opendir(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_closedir(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_readdir(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_rewinddir(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_alphasort(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_scandir(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_android_log_print(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_android_log_vprint(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_puts(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_printf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fprintf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_vfprintf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_sprintf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_snprintf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_vsprintf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_vsnprintf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_sscanf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_vfscanf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fdopen(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_aeabi_idiv(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_aeabi_idivmod(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_aeabi_uidiv(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_aeabi_uidivmod(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_aeabi_ldivmod(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_aeabi_uldivmod(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_sinf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_cosf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_tanf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_asinf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_acosf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_atanf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_atan2f(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_sqrtf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_powf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_expf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_logf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_log10f(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_ceilf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_floorf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fmodf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_floor_double(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_sqrt_double(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fmaf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fmaxf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_fminf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_nextafterf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_frexp(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_ldexp(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);
uint32_t wrap_qsort(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp);

#ifdef __cplusplus
}
#endif

#endif /* LIBC_INTERNAL_H */
