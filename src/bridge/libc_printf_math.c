#include "libc_internal.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Logging & Printing */
static void format_guest_args(elf32_image_t *img, char *out, size_t max_out, const char *fmt, const uint32_t *args, int max_args) {
    if (!out || max_out == 0) return;
    if (!fmt) { out[0] = '\0'; return; }

    char *dst = out;
    char *dst_end = out + max_out - 1;
    int arg_idx = 0;

    for (const char *p = fmt; *p && dst < dst_end; ++p) {
        if (*p == '%' && *(p + 1)) {
            p++;
            if (*p == '%') {
                *dst++ = '%';
                continue;
            }
            char spec[32];
            spec[0] = '%';
            int sidx = 1;
            while (*p && !isalpha((unsigned char)*p) && sidx < 28) {
                spec[sidx++] = *p++;
            }
            spec[sidx++] = *p;
            spec[sidx] = '\0';

            char formatted[1024];
            formatted[0] = '\0';

            if (*p == 's') {
                uint32_t str_addr = (args && arg_idx < max_args) ? args[arg_idx++] : 0;
                const char *s = str_addr ? (const char*)G_PTR(str_addr) : NULL;
                snprintf(formatted, sizeof(formatted), spec, s ? s : "(null)");
            } else if (*p == 'f' || *p == 'g' || *p == 'e' || *p == 'G' || *p == 'E') {
                if (arg_idx & 1) arg_idx++;
                double dval = 0.0;
                if (args && arg_idx + 1 < max_args) {
                    memcpy(&dval, &args[arg_idx], 8);
                    arg_idx += 2;
                }
                snprintf(formatted, sizeof(formatted), spec, dval);
            } else if (*p == 'l' || *p == 'd' || *p == 'i' || *p == 'u' || *p == 'x' || *p == 'X' || *p == 'c' || *p == 'p') {
                if (strstr(spec, "ll") || strstr(spec, "I64")) {
                    if (arg_idx & 1) arg_idx++;
                    uint64_t val64 = 0;
                    if (args && arg_idx + 1 < max_args) {
                        memcpy(&val64, &args[arg_idx], 8);
                        arg_idx += 2;
                    }
                    snprintf(formatted, sizeof(formatted), spec, val64);
                } else {
                    uint32_t val = (args && arg_idx < max_args) ? args[arg_idx++] : 0;
                    snprintf(formatted, sizeof(formatted), spec, val);
                }
            } else {
                uint32_t val = (args && arg_idx < max_args) ? args[arg_idx++] : 0;
                snprintf(formatted, sizeof(formatted), spec, val);
            }

            size_t flen = strlen(formatted);
            size_t space = dst_end - dst;
            if (flen > space) flen = space;
            memcpy(dst, formatted, flen);
            dst += flen;
        } else {
            *dst++ = *p;
        }
    }
    *dst = '\0';
}

uint32_t wrap_android_log_print(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!s_libc_debug_mode) return 1;
    const char *tag = (const char*)G_PTR(r1);
    const char *fmt = (const char*)G_PTR(r2);
    if (!tag) tag = "Android";
    if (!fmt) fmt = "";

    uint32_t args[32];
    args[0] = r3;
    for (int i = 0; i < 31; ++i) args[1 + i] = READ_STACK(i);

    char buf[2048];
    format_guest_args(img, buf, sizeof(buf), fmt, args, 32);
    printf("[Log:%s] %s\n", tag, buf);
    return 1;
}

uint32_t wrap_android_log_vprint(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!s_libc_debug_mode) return 1;
    const char *tag = (const char*)G_PTR(r1);
    const char *fmt = (const char*)G_PTR(r2);
    const uint32_t *ap = (const uint32_t*)G_PTR(r3);
    if (!tag) tag = "Android";
    if (!fmt) fmt = "";

    char buf[2048];
    format_guest_args(img, buf, sizeof(buf), fmt, ap, ap ? 32 : 0);
    printf("[Log:%s] %s\n", tag, buf);
    return 1;
}

uint32_t wrap_puts(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!s_libc_debug_mode) return 0;
    const char *s = (const char*)G_PTR(r0);
    return s ? (uint32_t)puts(s) : 0;
}

uint32_t wrap_printf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!s_libc_debug_mode) return 0;
    const char *fmt = (const char*)G_PTR(r0);
    if (!fmt) return 0;

    uint32_t args[32];
    args[0] = r1;
    args[1] = r2;
    args[2] = r3;
    for (int i = 0; i < 29; ++i) args[3 + i] = READ_STACK(i);

    char buf[4096];
    format_guest_args(img, buf, sizeof(buf), fmt, args, 32);
    fputs(buf, stdout);
    fflush(stdout);
    return (uint32_t)strlen(buf);
}

uint32_t wrap_fprintf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    FILE *f = get_fd(img, r0);
    const char *fmt = (const char*)G_PTR(r1);
    if (!fmt) return 0;

    uint32_t args[32];
    args[0] = r2;
    args[1] = r3;
    for (int i = 0; i < 30; ++i) args[2 + i] = READ_STACK(i);

    char buf[4096];
    format_guest_args(img, buf, sizeof(buf), fmt, args, 32);
    if (f) {
        fputs(buf, f);
        fflush(f);
    } else {
        printf("%s", buf);
        fflush(stdout);
    }
    return (uint32_t)strlen(buf);
}

uint32_t wrap_vfprintf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    FILE *f = get_fd(img, r0);
    const char *fmt = (const char*)G_PTR(r1);
    const uint32_t *ap = (const uint32_t*)G_PTR(r2);
    if (!fmt) return 0;

    char buf[4096];
    format_guest_args(img, buf, sizeof(buf), fmt, ap, ap ? 32 : 0);
    if (f) {
        fputs(buf, f);
        fflush(f);
    } else {
        printf("%s", buf);
        fflush(stdout);
    }
    return (uint32_t)strlen(buf);
}

uint32_t wrap_sprintf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0 || !r1) return 0;
    char *dst = (char*)G_PTR(r0);
    const char *fmt = (const char*)G_PTR(r1);
    if (!dst || !fmt) return 0;

    uint32_t args[32];
    args[0] = r2;
    args[1] = r3;
    for (int i = 0; i < 30; ++i) args[2 + i] = READ_STACK(i);

    char buf[4096];
    format_guest_args(img, buf, sizeof(buf), fmt, args, 32);
    strcpy(dst, buf);
    return (uint32_t)strlen(buf);
}

uint32_t wrap_snprintf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0 || !r2) return 0;
    char *dst = (char*)G_PTR(r0);
    size_t max_len = r1;
    const char *fmt = (const char*)G_PTR(r2);
    if (!dst || !fmt) return 0;

    uint32_t args[32];
    args[0] = r3;
    for (int i = 0; i < 31; ++i) args[1 + i] = READ_STACK(i);

    char buf[4096];
    format_guest_args(img, buf, sizeof(buf), fmt, args, 32);
    if (max_len > 0) {
        strncpy(dst, buf, max_len - 1);
        dst[max_len - 1] = '\0';
    }
    return (uint32_t)strlen(buf);
}

uint32_t wrap_vsprintf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0 || !r1) return 0;
    char *dst = (char*)G_PTR(r0);
    const char *fmt = (const char*)G_PTR(r1);
    const uint32_t *ap = (const uint32_t*)G_PTR(r2);
    if (!dst || !fmt) return 0;

    char buf[4096];
    format_guest_args(img, buf, sizeof(buf), fmt, ap, ap ? 32 : 0);
    strcpy(dst, buf);
    return (uint32_t)strlen(buf);
}

uint32_t wrap_vsnprintf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0 || !r2) return 0;
    char *dst = (char*)G_PTR(r0);
    size_t max_len = r1;
    const char *fmt = (const char*)G_PTR(r2);
    const uint32_t *ap = (const uint32_t*)G_PTR(r3);
    if (!dst || !fmt) return 0;

    char buf[4096];
    format_guest_args(img, buf, sizeof(buf), fmt, ap, ap ? 32 : 0);
    if (max_len > 0) {
        strncpy(dst, buf, max_len - 1);
        dst[max_len - 1] = '\0';
    }
    return (uint32_t)strlen(buf);
}

uint32_t wrap_sscanf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *str = (const char*)G_PTR(r0);
    const char *fmt = (const char*)G_PTR(r1);
    if (!str || !fmt) return 0;

    uint32_t arg_ptrs[16];
    arg_ptrs[0] = r2;
    arg_ptrs[1] = r3;
    for (int i = 0; i < 14; ++i) arg_ptrs[2 + i] = READ_STACK(i);

    void *host_ptrs[16];
    for (int i = 0; i < 16; ++i) {
        host_ptrs[i] = arg_ptrs[i] ? G_PTR(arg_ptrs[i]) : NULL;
    }
    return (uint32_t)sscanf(str, fmt, host_ptrs[0], host_ptrs[1], host_ptrs[2], host_ptrs[3],
                            host_ptrs[4], host_ptrs[5], host_ptrs[6], host_ptrs[7]);
}

uint32_t wrap_vfscanf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    return 0;
}

uint32_t wrap_fdopen(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    return r0;
}

/* ARM aeabi math */
uint32_t wrap_aeabi_idiv(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    int32_t a = (int32_t)r0;
    int32_t b = (int32_t)r1;
    return (b != 0) ? (uint32_t)(a / b) : 0;
}

uint32_t wrap_aeabi_idivmod(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    int32_t a = (int32_t)r0;
    int32_t b = (int32_t)r1;
    if (b != 0) {
        g_guest_ret_r1 = (uint32_t)(a % b);
        g_has_guest_ret_r1 = 1;
        return (uint32_t)(a / b);
    }
    return 0;
}

uint32_t wrap_aeabi_uidiv(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    return (r1 != 0) ? (r0 / r1) : 0;
}

uint32_t wrap_aeabi_uidivmod(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (r1 != 0) {
        g_guest_ret_r1 = r0 % r1;
        g_has_guest_ret_r1 = 1;
        return r0 / r1;
    }
    return 0;
}

uint32_t wrap_aeabi_ldivmod(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    int64_t a = ((int64_t)r1 << 32) | r0;
    int64_t b = ((int64_t)r3 << 32) | r2;
    if (b != 0) {
        int64_t q = a / b;
        g_guest_ret_r1 = (uint32_t)(q >> 32);
        g_has_guest_ret_r1 = 1;
        return (uint32_t)q;
    }
    return 0;
}

uint32_t wrap_aeabi_uldivmod(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    uint64_t a = ((uint64_t)r1 << 32) | r0;
    uint64_t b = ((uint64_t)r3 << 32) | r2;
    if (b != 0) {
        uint64_t q = a / b;
        g_guest_ret_r1 = (uint32_t)(q >> 32);
        g_has_guest_ret_r1 = 1;
        return (uint32_t)q;
    }
    return 0;
}

/* Math functions */
uint32_t wrap_sinf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x; memcpy(&x, &r0, 4); float res = sinf(x); uint32_t out; memcpy(&out, &res, 4); return out;
}
uint32_t wrap_cosf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x; memcpy(&x, &r0, 4); float res = cosf(x); uint32_t out; memcpy(&out, &res, 4); return out;
}
uint32_t wrap_tanf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x; memcpy(&x, &r0, 4); float res = tanf(x); uint32_t out; memcpy(&out, &res, 4); return out;
}
uint32_t wrap_asinf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x; memcpy(&x, &r0, 4); float res = asinf(x); uint32_t out; memcpy(&out, &res, 4); return out;
}
uint32_t wrap_acosf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x; memcpy(&x, &r0, 4); float res = acosf(x); uint32_t out; memcpy(&out, &res, 4); return out;
}
uint32_t wrap_atanf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x; memcpy(&x, &r0, 4); float res = atanf(x); uint32_t out; memcpy(&out, &res, 4); return out;
}
uint32_t wrap_atan2f(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float y, x; memcpy(&y, &r0, 4); memcpy(&x, &r1, 4); float res = atan2f(y, x); uint32_t out; memcpy(&out, &res, 4); return out;
}
uint32_t wrap_sqrtf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x; memcpy(&x, &r0, 4); float res = sqrtf(x); uint32_t out; memcpy(&out, &res, 4); return out;
}
uint32_t wrap_powf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x, y; memcpy(&x, &r0, 4); memcpy(&y, &r1, 4); float res = powf(x, y); uint32_t out; memcpy(&out, &res, 4); return out;
}
uint32_t wrap_expf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x; memcpy(&x, &r0, 4); float res = expf(x); uint32_t out; memcpy(&out, &res, 4); return out;
}
uint32_t wrap_logf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x; memcpy(&x, &r0, 4); float res = logf(x); uint32_t out; memcpy(&out, &res, 4); return out;
}
uint32_t wrap_log10f(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x; memcpy(&x, &r0, 4); float res = log10f(x); uint32_t out; memcpy(&out, &res, 4); return out;
}
uint32_t wrap_ceilf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x; memcpy(&x, &r0, 4); float res = ceilf(x); uint32_t out; memcpy(&out, &res, 4); return out;
}
uint32_t wrap_floorf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x; memcpy(&x, &r0, 4); float res = floorf(x); uint32_t out; memcpy(&out, &res, 4); return out;
}
uint32_t wrap_fmodf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x, y; memcpy(&x, &r0, 4); memcpy(&y, &r1, 4); float res = fmodf(x, y); uint32_t out; memcpy(&out, &res, 4); return out;
}
uint32_t wrap_floor_double(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    double val; uint32_t parts[2] = { r0, r1 }; memcpy(&val, parts, 8); double res = floor(val); memcpy(parts, &res, 8);
    g_guest_ret_r1 = parts[1]; g_has_guest_ret_r1 = 1; return parts[0];
}
uint32_t wrap_sqrt_double(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    double val; uint32_t parts[2] = { r0, r1 }; memcpy(&val, parts, 8); double res = sqrt(val); memcpy(parts, &res, 8);
    g_guest_ret_r1 = parts[1]; g_has_guest_ret_r1 = 1; return parts[0];
}

uint32_t wrap_fmaf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x, y, z;
    memcpy(&x, &r0, 4);
    memcpy(&y, &r1, 4);
    memcpy(&z, &r2, 4);
    float res = fmaf(x, y, z);
    uint32_t out;
    memcpy(&out, &res, 4);
    return out;
}

uint32_t wrap_fmaxf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x, y;
    memcpy(&x, &r0, 4);
    memcpy(&y, &r1, 4);
    float res = fmaxf(x, y);
    uint32_t out;
    memcpy(&out, &res, 4);
    return out;
}

uint32_t wrap_fminf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x, y;
    memcpy(&x, &r0, 4);
    memcpy(&y, &r1, 4);
    float res = fminf(x, y);
    uint32_t out;
    memcpy(&out, &res, 4);
    return out;
}

uint32_t wrap_nextafterf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float x, y;
    memcpy(&x, &r0, 4);
    memcpy(&y, &r1, 4);
    float res = nextafterf(x, y);
    uint32_t out;
    memcpy(&out, &res, 4);
    return out;
}

uint32_t wrap_frexp(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    uint32_t in_words[2] = { r0, r1 };
    double x;
    memcpy(&x, in_words, 8);
    int exp_val = 0;
    double res = frexp(x, &exp_val);
    void *dst = G_PTR(r2);
    if (dst) {
        memcpy(dst, &exp_val, 4);
    }
    uint32_t out_words[2];
    memcpy(out_words, &res, 8);
    g_guest_ret_r1 = out_words[1];
    g_has_guest_ret_r1 = 1;
    return out_words[0];
}

uint32_t wrap_ldexp(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    uint32_t in_words[2] = { r0, r1 };
    double x;
    memcpy(&x, in_words, 8);
    double res = ldexp(x, (int)r2);
    uint32_t out_words[2];
    memcpy(out_words, &res, 8);
    g_guest_ret_r1 = out_words[1];
    g_has_guest_ret_r1 = 1;
    return out_words[0];
}
