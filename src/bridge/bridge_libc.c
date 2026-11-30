#include "libc_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint32_t wrap_gmtime_r(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0 || !r1) return 0;
    const time_t *tp = (const time_t*)G_PTR(r0);
    struct tm *res = (struct tm*)G_PTR(r1);
    if (tp && res) {
        struct tm *gm = gmtime(tp);
        if (gm) {
            *res = *gm;
            return r1;
        }
    }
    return 0;
}


static uint32_t wrap_dup(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    return r0;
}

/* Time functions */
static uint32_t wrap_time(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    time_t t = time(NULL);
    void *p = G_PTR(r0);
    if (p) memcpy(p, &t, 4);
    return (uint32_t)t;
}

static uint32_t wrap_gettimeofday(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    void *p0 = G_PTR(r0);
    void *p4 = G_PTR(r0 + 4);
    if (p0 && p4) {
        static LARGE_INTEGER freq, start;
        static int init = 0;
        if (!init) { QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&start); init = 1; }
        LARGE_INTEGER now; QueryPerformanceCounter(&now);
        uint64_t us = (now.QuadPart - start.QuadPart) * 1000000ull / freq.QuadPart;
        uint32_t tv_sec = (uint32_t)(us / 1000000ull);
        uint32_t tv_usec = (uint32_t)(us % 1000000ull);
        memcpy(p0, &tv_sec, 4);
        memcpy(p4, &tv_usec, 4);
    }
    return 0;
}

static uint32_t wrap_clock_gettime(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    void *p0 = G_PTR(r1);
    void *p4 = G_PTR(r1 + 4);
    if (p0 && p4) {
        static LARGE_INTEGER freq, start;
        static int init = 0;
        if (!init) { QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&start); init = 1; }
        LARGE_INTEGER now; QueryPerformanceCounter(&now);
        uint64_t ns = (now.QuadPart - start.QuadPart) * 1000000000ull / freq.QuadPart;
        uint32_t tv_sec = (uint32_t)(ns / 1000000000ull);
        uint32_t tv_nsec = (uint32_t)(ns % 1000000000ull);
        memcpy(p0, &tv_sec, 4);
        memcpy(p4, &tv_nsec, 4);
    }
    return 0;
}

static uint32_t wrap_usleep(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    uint32_t ms = r0 / 1000;
    if (ms > 50) ms = 50;
    Sleep(ms);
    return 0;
}

static uint32_t wrap_sleep(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    Sleep(r0 * 1000);
    return 0;
}

static uint32_t wrap_localtime(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    void *src = G_PTR(r0);
    if (!src) return 0;
    time_t t; memcpy(&t, src, sizeof(time_t));
    struct tm *tm_val = localtime(&t);
    if (!tm_val) return 0;
    _Static_assert(sizeof(struct tm) <= GUEST_LOCALTIME_SIZE, "struct tm does not fit its guest slot");
    void *dst = G_PTR(GUEST_LOCALTIME_ADDR);
    if (dst) memcpy(dst, tm_val, sizeof(struct tm));
    return GUEST_LOCALTIME_ADDR;
}

/* Random & Misc */
static uint32_t wrap_rand(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { return (uint32_t)rand(); }
static uint32_t wrap_srand(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { srand(r0); return 0; }
static uint32_t wrap_errno(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { return GUEST_ERRNO_ADDR; }
static uint32_t wrap_getenv(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (s_libc_debug_mode) {
        const char *name = r0 ? (const char*)G_PTR(r0) : "<null>";
        fprintf(stderr, "[TRANSLATOR LIBC] getenv('%s') -> NULL\n", name);
    }
    return 0;
}
static uint32_t wrap_getpid(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { return 1000; }

#define DEFINE_STUB_RET0(name) \
    static uint32_t wrap_stub_##name(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { \
        if (s_libc_debug_mode) { \
            static int s_logged = 0; \
            if (s_logged++ < 5) { \
                fprintf(stderr, "[TRANSLATOR UNHANDLED LIBC] " #name "(r0=0x%x, r1=0x%x, r2=0x%x, r3=0x%x, lr=0x%08X) -> ret 0\n", r0, r1, r2, r3, g_guest_lr); \
            } \
        } \
        return 0; \
    }

#define DEFINE_STUB_RET_NEG1(name) \
    static uint32_t wrap_stub_##name(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { \
        if (s_libc_debug_mode) { \
            static int s_logged = 0; \
            if (s_logged++ < 5) { \
                fprintf(stderr, "[TRANSLATOR UNHANDLED LIBC] " #name "(r0=0x%x, r1=0x%x, r2=0x%x, r3=0x%x, lr=0x%08X) -> ret -1\n", r0, r1, r2, r3, g_guest_lr); \
            } \
        } \
        return (uint32_t)-1; \
    }

DEFINE_STUB_RET0(chmod)
DEFINE_STUB_RET0(fchmod)
DEFINE_STUB_RET0(fchown)
DEFINE_STUB_RET0(fcntl)
DEFINE_STUB_RET0(fsync)
DEFINE_STUB_RET0(ftruncate)
DEFINE_STUB_RET0(ioctl)
DEFINE_STUB_RET0(getpwuid)
DEFINE_STUB_RET0(utimes)
DEFINE_STUB_RET0(alarm)
DEFINE_STUB_RET0(bsd_signal)
DEFINE_STUB_RET0(sigaction)
DEFINE_STUB_RET0(setjmp)
DEFINE_STUB_RET0(longjmp)
DEFINE_STUB_RET0(sigsetjmp)
DEFINE_STUB_RET0(siglongjmp)
DEFINE_STUB_RET0(aeabi_unwind_cpp_pr0)
DEFINE_STUB_RET0(aeabi_unwind_cpp_pr1)
DEFINE_STUB_RET0(getuid)
DEFINE_STUB_RET0(geteuid)
DEFINE_STUB_RET0(getgid)
DEFINE_STUB_RET0(getegid)
DEFINE_STUB_RET0(pthread_mutex_init)
DEFINE_STUB_RET0(pthread_mutex_lock)
DEFINE_STUB_RET0(pthread_mutex_trylock)
DEFINE_STUB_RET0(pthread_mutex_unlock)
DEFINE_STUB_RET0(pthread_mutex_destroy)
DEFINE_STUB_RET0(pthread_mutexattr_init)
DEFINE_STUB_RET0(pthread_mutexattr_destroy)
DEFINE_STUB_RET0(pthread_mutexattr_settype)
DEFINE_STUB_RET0(pthread_cond_init)
DEFINE_STUB_RET0(pthread_cond_destroy)
DEFINE_STUB_RET0(pthread_cond_signal)
DEFINE_STUB_RET0(pthread_cond_broadcast)
DEFINE_STUB_RET0(pthread_cond_wait)
DEFINE_STUB_RET0(pthread_key_create)
DEFINE_STUB_RET0(pthread_key_delete)
DEFINE_STUB_RET0(pthread_getspecific)
DEFINE_STUB_RET0(pthread_setspecific)
DEFINE_STUB_RET0(pthread_attr_init)
DEFINE_STUB_RET0(pthread_attr_destroy)
DEFINE_STUB_RET0(pthread_attr_setstacksize)
DEFINE_STUB_RET0(pthread_attr_setdetachstate)
DEFINE_STUB_RET0(pthread_create)
DEFINE_STUB_RET0(pthread_join)
DEFINE_STUB_RET0(pthread_exit)
DEFINE_STUB_RET0(pthread_once)
DEFINE_STUB_RET0(pthread_self)
DEFINE_STUB_RET0(pthread_setschedparam)
DEFINE_STUB_RET0(cxa_atexit)
DEFINE_STUB_RET0(cxa_finalize)
DEFINE_STUB_RET0(aeabi_atexit)
DEFINE_STUB_RET0(dlopen)
DEFINE_STUB_RET0(dlsym)
DEFINE_STUB_RET0(dlclose)
DEFINE_STUB_RET0(dlerror)
DEFINE_STUB_RET0(dladdr)
DEFINE_STUB_RET0(Unwind_Resume)
DEFINE_STUB_RET0(Unwind_RaiseException)
DEFINE_STUB_RET0(Unwind_DeleteException)
DEFINE_STUB_RET0(Unwind_GetLanguageSpecificData)
DEFINE_STUB_RET0(Unwind_GetRegionStart)
DEFINE_STUB_RET0(Unwind_VRS_Get)
DEFINE_STUB_RET0(Unwind_VRS_Set)
DEFINE_STUB_RET0(gnu_unwind_frame)
DEFINE_STUB_RET0(gethostbyname)
DEFINE_STUB_RET0(gethostname)
DEFINE_STUB_RET0(freeaddrinfo)
DEFINE_STUB_RET0(inet_ntoa)
DEFINE_STUB_RET0(inet_ntop)

DEFINE_STUB_RET_NEG1(socket)
DEFINE_STUB_RET_NEG1(connect)
DEFINE_STUB_RET_NEG1(bind)
DEFINE_STUB_RET_NEG1(listen)
DEFINE_STUB_RET_NEG1(accept)
DEFINE_STUB_RET_NEG1(send)
DEFINE_STUB_RET_NEG1(recv)
DEFINE_STUB_RET_NEG1(shutdown)
DEFINE_STUB_RET_NEG1(poll)
DEFINE_STUB_RET_NEG1(select)
DEFINE_STUB_RET_NEG1(setsockopt)
DEFINE_STUB_RET_NEG1(getsockopt)
DEFINE_STUB_RET_NEG1(getsockname)
DEFINE_STUB_RET_NEG1(getpeername)
DEFINE_STUB_RET_NEG1(getaddrinfo)
DEFINE_STUB_RET_NEG1(inet_addr)
DEFINE_STUB_RET_NEG1(inet_pton)

static uint32_t wrap_assert2(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *file = r0 ? (const char*)G_PTR(r0) : "unknown";
    const char *func = r2 ? (const char*)G_PTR(r2) : "unknown";
    const char *expr = r3 ? (const char*)G_PTR(r3) : "unknown";
    fprintf(stderr, "[-] ASSERTION FAILED: %s:%d in %s(): %s\n", file, r1, func, expr);
    return 0;
}

static uint32_t wrap_uname(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0) return (uint32_t)-1;
    uint8_t *p = img->mem + r0;
    memset(p, 0, 65 * 6);
    strncpy((char*)(p + 0),   "Linux", 64);
    strncpy((char*)(p + 65),  "localhost", 64);
    strncpy((char*)(p + 130), "3.4.0-pop2-pc", 64);
    strncpy((char*)(p + 195), "#1 SMP PREEMPT 2026", 64);
    strncpy((char*)(p + 260), "armv7l", 64);
    strncpy((char*)(p + 325), "localdomain", 64);
    return 0;
}

static volatile int g_exit_requested = 0;
static int g_exit_code = 0;

void bridge_request_exit(int exit_code) {
    g_exit_requested = 1;
    g_exit_code = exit_code;
}

int bridge_is_exit_requested(void) {
    return g_exit_requested;
}

int bridge_get_exit_code(void) {
    return g_exit_code;
}

static uint32_t wrap_abort(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    fprintf(stderr, "[-] Guest called abort()! lr=0x%08X pc=0x%08X sp=0x%08X\n", g_guest_lr, g_guest_pc, sp);
    bridge_request_exit(1);
    return 0;
}

static uint32_t wrap_stack_chk_fail(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    fprintf(stderr, "[-] Guest called __stack_chk_fail! lr=0x%08X pc=0x%08X sp=0x%08X\n", g_guest_lr, g_guest_pc, sp);
    return 0;
}

static uint32_t wrap_exit(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (s_libc_debug_mode) {
        fprintf(stderr, "[-] Guest called exit(%d)! sp=0x%08X\n", r0, sp);
    }
    bridge_request_exit((int)r0);
    return 0;
}

/* Dispatch table */
struct LibcDispatch {
    const char *name;
    svc_handler_fn fn;
};

static const struct LibcDispatch s_libc_table[] = {
    {"malloc", wrap_malloc},
    {"free", wrap_free},
    {"calloc", wrap_calloc},
    {"realloc", wrap_realloc},
    {"memalign", wrap_memalign},
    {"dlmalloc_usable_size", wrap_dlmalloc_usable_size},
    {"memcpy", wrap_memcpy},
    {"memmove", wrap_memmove},
    {"memset", wrap_memset},
    {"memcmp", wrap_memcmp},
    {"memchr", wrap_memchr},
    {"memrchr", wrap_memrchr},
    {"memmem", wrap_memmem},
    {"strlen", wrap_strlen},
    {"strcmp", wrap_strcmp},
    {"strncmp", wrap_strncmp},
    {"strcpy", wrap_strcpy},
    {"strncpy", wrap_strncpy},
    {"strcat", wrap_strcat},
    {"strncat", wrap_strncat},
    {"strlcat", wrap_strlcat},
    {"strstr", wrap_strstr},
    {"strchr", wrap_strchr},
    {"strrchr", wrap_strrchr},
    {"strcspn", wrap_strcspn},
    {"strdup", wrap_strdup},
    {"strcasecmp", wrap_strcasecmp},
    {"strncasecmp", wrap_strncasecmp},
    {"strerror", wrap_strerror},
    {"strerror_r", wrap_strerror_r},
    {"strtok_r", wrap_strtok_r},
    {"atoi", wrap_atoi},
    {"atol", wrap_atol},
    {"strtol", wrap_strtol},
    {"strtoul", wrap_strtoul},
    {"strtod", wrap_strtod},
    {"tolower", wrap_tolower},
    {"toupper", wrap_toupper},
    {"isalnum", wrap_isalnum},
    {"isalpha", wrap_isalpha},
    {"isdigit", wrap_isdigit},
    {"isspace", wrap_isspace},
    {"isxdigit", wrap_isxdigit},
    {"ispunct", wrap_ispunct},
    {"isupper", wrap_isupper},
    {"islower", wrap_islower},
    {"iscntrl", wrap_iscntrl},
    {"fopen", wrap_fopen},
    {"fclose", wrap_fclose},
    {"fread", wrap_fread},
    {"fwrite", wrap_fwrite},
    {"fseek", wrap_fseek},
    {"ftell", wrap_ftell},
    {"fflush", wrap_fflush},
    {"fgetc", wrap_fgetc},
    {"fputc", wrap_fputc},
    {"fgets", wrap_fgets},
    {"fputs", wrap_fputs},
    {"ungetc", wrap_ungetc},
    {"ferror", wrap_ferror},
    {"setvbuf", wrap_setvbuf},
    {"open", wrap_open},
    {"close", wrap_close},
    {"read", wrap_read},
    {"write", wrap_write},
    {"lseek", wrap_lseek},
    {"stat", wrap_stat},
    {"lstat", wrap_stat},
    {"fstat", wrap_fstat},
    {"access", wrap_access},
    {"unlink", wrap_unlink},
    {"remove", wrap_unlink},
    {"mkdir", wrap_mkdir},
    {"rmdir", wrap_rmdir},
    {"getcwd", wrap_getcwd},
    {"sprintf", wrap_sprintf},
    {"snprintf", wrap_snprintf},
    {"vsprintf", wrap_vsprintf},
    {"vsnprintf", wrap_vsnprintf},
    {"printf", wrap_printf},
    {"fprintf", wrap_fprintf},
    {"vfprintf", wrap_vfprintf},
    {"sscanf", wrap_sscanf},
    {"vfscanf", wrap_vfscanf},
    {"fdopen", wrap_fdopen},
    {"puts", wrap_puts},
    {"__android_log_print", wrap_android_log_print},
    {"__android_log_vprint", wrap_android_log_vprint},
    {"basename", wrap_basename},
    {"dup", wrap_dup},
    {"mmap", wrap_mmap},
    {"munmap", wrap_munmap},
    {"opendir", wrap_opendir},
    {"closedir", wrap_closedir},
    {"readdir", wrap_readdir},
    {"rewinddir", wrap_rewinddir},
    {"scandir", wrap_scandir},
    {"alphasort", wrap_alphasort},
    {"qsort", wrap_qsort},
    {"uname", wrap_uname},
    {"gmtime_r", wrap_gmtime_r},
    {"chmod", wrap_stub_chmod},
    {"fchmod", wrap_stub_fchmod},
    {"fchown", wrap_stub_fchown},
    {"fcntl", wrap_stub_fcntl},
    {"fsync", wrap_stub_fsync},
    {"ftruncate", wrap_stub_ftruncate},
    {"ioctl", wrap_stub_ioctl},
    {"getpwuid", wrap_stub_getpwuid},
    {"utimes", wrap_stub_utimes},
    {"alarm", wrap_stub_alarm},
    {"bsd_signal", wrap_stub_bsd_signal},
    {"sigaction", wrap_stub_sigaction},
    {"setjmp", wrap_stub_setjmp},
    {"longjmp", wrap_stub_longjmp},
    {"sigsetjmp", wrap_stub_sigsetjmp},
    {"siglongjmp", wrap_stub_siglongjmp},
    {"__aeabi_unwind_cpp_pr0", wrap_stub_aeabi_unwind_cpp_pr0},
    {"__aeabi_unwind_cpp_pr1", wrap_stub_aeabi_unwind_cpp_pr1},
    {"__aeabi_idiv", wrap_aeabi_idiv},
    {"__aeabi_idivmod", wrap_aeabi_idivmod},
    {"__aeabi_uidiv", wrap_aeabi_uidiv},
    {"__aeabi_uidivmod", wrap_aeabi_uidivmod},
    {"__aeabi_ldivmod", wrap_aeabi_ldivmod},
    {"__aeabi_uldivmod", wrap_aeabi_uldivmod},
    {"sinf", wrap_sinf},
    {"cosf", wrap_cosf},
    {"tanf", wrap_tanf},
    {"asinf", wrap_asinf},
    {"acosf", wrap_acosf},
    {"atanf", wrap_atanf},
    {"atan2f", wrap_atan2f},
    {"sqrtf", wrap_sqrtf},
    {"powf", wrap_powf},
    {"expf", wrap_expf},
    {"logf", wrap_logf},
    {"log10f", wrap_log10f},
    {"ceilf", wrap_ceilf},
    {"floorf", wrap_floorf},
    {"floor", wrap_floor_double},
    {"sqrt", wrap_sqrt_double},
    {"fmodf", wrap_fmodf},
    {"fmaf", wrap_fmaf},
    {"fmaxf", wrap_fmaxf},
    {"fminf", wrap_fminf},
    {"nextafterf", wrap_nextafterf},
    {"frexp", wrap_frexp},
    {"ldexp", wrap_ldexp},
    {"time", wrap_time},
    {"gettimeofday", wrap_gettimeofday},
    {"clock_gettime", wrap_clock_gettime},
    {"usleep", wrap_usleep},
    {"sleep", wrap_sleep},
    {"localtime", wrap_localtime},
    {"rand", wrap_rand},
    {"lrand48", wrap_rand},
    {"srand", wrap_srand},
    {"srand48", wrap_srand},
    {"__errno", wrap_errno},
    {"getenv", wrap_getenv},
    {"getpid", wrap_getpid},
    {"getuid", wrap_stub_getuid},
    {"geteuid", wrap_stub_geteuid},
    {"getgid", wrap_stub_getgid},
    {"getegid", wrap_stub_getegid},
    {"pthread_mutex_init", wrap_stub_pthread_mutex_init},
    {"pthread_mutex_lock", wrap_stub_pthread_mutex_lock},
    {"pthread_mutex_trylock", wrap_stub_pthread_mutex_trylock},
    {"pthread_mutex_unlock", wrap_stub_pthread_mutex_unlock},
    {"pthread_mutex_destroy", wrap_stub_pthread_mutex_destroy},
    {"pthread_mutexattr_init", wrap_stub_pthread_mutexattr_init},
    {"pthread_mutexattr_destroy", wrap_stub_pthread_mutexattr_destroy},
    {"pthread_mutexattr_settype", wrap_stub_pthread_mutexattr_settype},
    {"pthread_cond_init", wrap_stub_pthread_cond_init},
    {"pthread_cond_destroy", wrap_stub_pthread_cond_destroy},
    {"pthread_cond_signal", wrap_stub_pthread_cond_signal},
    {"pthread_cond_broadcast", wrap_stub_pthread_cond_broadcast},
    {"pthread_cond_wait", wrap_stub_pthread_cond_wait},
    {"pthread_key_create", wrap_stub_pthread_key_create},
    {"pthread_key_delete", wrap_stub_pthread_key_delete},
    {"pthread_getspecific", wrap_stub_pthread_getspecific},
    {"pthread_setspecific", wrap_stub_pthread_setspecific},
    {"pthread_attr_init", wrap_stub_pthread_attr_init},
    {"pthread_attr_destroy", wrap_stub_pthread_attr_destroy},
    {"pthread_attr_setstacksize", wrap_stub_pthread_attr_setstacksize},
    {"pthread_attr_setdetachstate", wrap_stub_pthread_attr_setdetachstate},
    {"pthread_create", wrap_stub_pthread_create},
    {"pthread_join", wrap_stub_pthread_join},
    {"pthread_exit", wrap_stub_pthread_exit},
    {"pthread_once", wrap_stub_pthread_once},
    {"pthread_self", wrap_stub_pthread_self},
    {"pthread_setschedparam", wrap_stub_pthread_setschedparam},
    {"__cxa_atexit", wrap_stub_cxa_atexit},
    {"__cxa_finalize", wrap_stub_cxa_finalize},
    {"__aeabi_atexit", wrap_stub_aeabi_atexit},
    {"__assert2", wrap_assert2},
    {"__stack_chk_fail", wrap_stack_chk_fail},
    {"abort", wrap_abort},
    {"exit", wrap_exit},
    {"dlopen", wrap_stub_dlopen},
    {"dlsym", wrap_stub_dlsym},
    {"dlclose", wrap_stub_dlclose},
    {"dlerror", wrap_stub_dlerror},
    {"dladdr", wrap_stub_dladdr},
    {"_Unwind_Resume", wrap_stub_Unwind_Resume},
    {"_Unwind_RaiseException", wrap_stub_Unwind_RaiseException},
    {"_Unwind_DeleteException", wrap_stub_Unwind_DeleteException},
    {"_Unwind_GetLanguageSpecificData", wrap_stub_Unwind_GetLanguageSpecificData},
    {"_Unwind_GetRegionStart", wrap_stub_Unwind_GetRegionStart},
    {"_Unwind_VRS_Get", wrap_stub_Unwind_VRS_Get},
    {"_Unwind_VRS_Set", wrap_stub_Unwind_VRS_Set},
    {"__gnu_unwind_frame", wrap_stub_gnu_unwind_frame},
    {"socket", wrap_stub_socket},
    {"connect", wrap_stub_connect},
    {"bind", wrap_stub_bind},
    {"listen", wrap_stub_listen},
    {"accept", wrap_stub_accept},
    {"send", wrap_stub_send},
    {"recv", wrap_stub_recv},
    {"shutdown", wrap_stub_shutdown},
    {"poll", wrap_stub_poll},
    {"select", wrap_stub_select},
    {"setsockopt", wrap_stub_setsockopt},
    {"getsockopt", wrap_stub_getsockopt},
    {"getsockname", wrap_stub_getsockname},
    {"getpeername", wrap_stub_getpeername},
    {"gethostbyname", wrap_stub_gethostbyname},
    {"gethostname", wrap_stub_gethostname},
    {"getaddrinfo", wrap_stub_getaddrinfo},
    {"freeaddrinfo", wrap_stub_freeaddrinfo},
    {"inet_addr", wrap_stub_inet_addr},
    {"inet_ntoa", wrap_stub_inet_ntoa},
    {"inet_ntop", wrap_stub_inet_ntop},
    {"inet_pton", wrap_stub_inet_pton},
    {NULL, NULL}
};

svc_handler_fn bridge_libc_lookup(const char *name) {
    for (int i = 0; s_libc_table[i].name != NULL; ++i) {
        if (strcmp(s_libc_table[i].name, name) == 0) {
            return s_libc_table[i].fn;
        }
    }
    return NULL;
}
