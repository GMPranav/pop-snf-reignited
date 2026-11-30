#include "libc_internal.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* String & memory operations */
uint32_t wrap_memcpy(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (r0 && r1 && r2) memcpy(G_PTR(r0), G_PTR(r1), r2);
    return r0;
}

uint32_t wrap_memmove(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (r0 && r1 && r2) memmove(G_PTR(r0), G_PTR(r1), r2);
    return r0;
}

uint32_t wrap_memset(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (r0 && r2) memset(G_PTR(r0), r1, r2);
    return r0;
}

uint32_t wrap_memcmp(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    return (r0 && r1 && r2) ? (uint32_t)memcmp(G_PTR(r0), G_PTR(r1), r2) : 0;
}

uint32_t wrap_memchr(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0) return 0;
    void *p = memchr(G_PTR(r0), r1, r2);
    return p ? (uint32_t)((uint8_t*)p - img->mem) : 0;
}

uint32_t wrap_memrchr(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0 || !r2) return 0;
    const uint8_t *s = (const uint8_t*)G_PTR(r0);
    for (int i = (int)r2 - 1; i >= 0; --i) {
        if (s[i] == (uint8_t)r1) return r0 + i;
    }
    return 0;
}

uint32_t wrap_memmem(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0 || !r2 || r1 < r3) return 0;
    const uint8_t *haystack = (const uint8_t*)G_PTR(r0);
    const uint8_t *needle = (const uint8_t*)G_PTR(r2);
    for (size_t i = 0; i <= r1 - r3; ++i) {
        if (memcmp(haystack + i, needle, r3) == 0) return r0 + (uint32_t)i;
    }
    return 0;
}

uint32_t wrap_strlen(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *s = (const char*)G_PTR(r0);
    return s ? (uint32_t)strlen(s) : 0;
}

uint32_t wrap_strcmp(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *s1 = (const char*)G_PTR(r0);
    const char *s2 = (const char*)G_PTR(r1);
    if (!s1 && !s2) return 0;
    if (!s1) return -1;
    if (!s2) return 1;
    return (uint32_t)strcmp(s1, s2);
}

uint32_t wrap_strncmp(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *s1 = (const char*)G_PTR(r0);
    const char *s2 = (const char*)G_PTR(r1);
    if (!s1 && !s2) return 0;
    if (!s1) return -1;
    if (!s2) return 1;
    return (uint32_t)strncmp(s1, s2, r2);
}

uint32_t wrap_strcpy(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    char *s1 = (char*)G_PTR(r0);
    const char *s2 = (const char*)G_PTR(r1);
    if (s1 && s2) strcpy(s1, s2);
    return r0;
}

uint32_t wrap_strncpy(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    char *s1 = (char*)G_PTR(r0);
    const char *s2 = (const char*)G_PTR(r1);
    if (s1 && s2) {
        /* Guest strings may overlap, so move rather than copy */
        size_t n = strnlen(s2, r2);
        memmove(s1, s2, n);
        memset(s1 + n, 0, r2 - n);
    }
    return r0;
}

uint32_t wrap_strcat(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    char *s1 = (char*)G_PTR(r0);
    const char *s2 = (const char*)G_PTR(r1);
    if (s1 && s2) memmove(s1 + strlen(s1), s2, strlen(s2) + 1);
    return r0;
}

uint32_t wrap_strncat(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    char *s1 = (char*)G_PTR(r0);
    const char *s2 = (const char*)G_PTR(r1);
    if (s1 && s2) {
        size_t end = strlen(s1);
        size_t n = strnlen(s2, r2);
        memmove(s1 + end, s2, n);
        s1[end + n] = '\0';
    }
    return r0;
}

uint32_t wrap_strlcat(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    char *dst = (char*)G_PTR(r0);
    const char *src = (const char*)G_PTR(r1);
    if (!dst || !src || !r2) return 0;
    size_t dlen = strlen(dst);
    size_t slen = strlen(src);
    if (dlen >= r2) return (uint32_t)(r2 + slen);
    size_t copy = (slen < r2 - dlen - 1) ? slen : (r2 - dlen - 1);
    memcpy(dst + dlen, src, copy);
    dst[dlen + copy] = '\0';
    return (uint32_t)(dlen + slen);
}

uint32_t wrap_strstr(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    char *s1 = (char*)G_PTR(r0);
    const char *s2 = (const char*)G_PTR(r1);
    if (!s1 || !s2) return 0;
    char *p = strstr(s1, s2);
    return p ? (uint32_t)((uint8_t*)p - img->mem) : 0;
}

uint32_t wrap_strchr(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    char *s = (char*)G_PTR(r0);
    if (!s) return 0;
    char *p = strchr(s, (int)r1);
    return p ? (uint32_t)((uint8_t*)p - img->mem) : 0;
}

uint32_t wrap_strrchr(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    char *s = (char*)G_PTR(r0);
    if (!s) return 0;
    char *p = strrchr(s, (int)r1);
    return p ? (uint32_t)((uint8_t*)p - img->mem) : 0;
}

uint32_t wrap_strcspn(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *s1 = (const char*)G_PTR(r0);
    const char *s2 = (const char*)G_PTR(r1);
    return (s1 && s2) ? (uint32_t)strcspn(s1, s2) : 0;
}

uint32_t wrap_strdup(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *s = (const char*)G_PTR(r0);
    if (!s) return 0;
    size_t len = strlen(s) + 1;
    uint32_t addr = guest_malloc(img, len, g_guest_lr);
    void *dst = G_PTR(addr);
    if (dst) memcpy(dst, s, len);
    return addr;
}

uint32_t wrap_strcasecmp(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *s1 = (const char*)G_PTR(r0);
    const char *s2 = (const char*)G_PTR(r1);
    if (!s1 && !s2) return 0;
    if (!s1) return -1;
    if (!s2) return 1;
    return (uint32_t)_stricmp(s1, s2);
}

uint32_t wrap_strncasecmp(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *s1 = (const char*)G_PTR(r0);
    const char *s2 = (const char*)G_PTR(r1);
    if (!s1 && !s2) return 0;
    if (!s1) return -1;
    if (!s2) return 1;
    return (uint32_t)_strnicmp(s1, s2, r2);
}

uint32_t wrap_strtol(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *s = (const char*)G_PTR(r0);
    if (!s) return 0;
    char *endptr = NULL;
    long val = strtol(s, &endptr, (int)r2);
    void *dst = G_PTR(r1);
    if (dst && endptr) {
        uint32_t end_addr = r0 + (uint32_t)(endptr - s);
        memcpy(dst, &end_addr, 4);
    }
    return (uint32_t)val;
}

uint32_t wrap_strtoul(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *s = (const char*)G_PTR(r0);
    if (!s) return 0;
    char *endptr = NULL;
    unsigned long val = strtoul(s, &endptr, (int)r2);
    void *dst = G_PTR(r1);
    if (dst && endptr) {
        uint32_t end_addr = r0 + (uint32_t)(endptr - s);
        memcpy(dst, &end_addr, 4);
    }
    return (uint32_t)val;
}

uint32_t wrap_strtod(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *s = (const char*)G_PTR(r0);
    if (!s) return 0;
    char *endptr = NULL;
    double val = strtod(s, &endptr);
    void *dst = G_PTR(r1);
    if (dst && endptr) {
        uint32_t end_addr = r0 + (uint32_t)(endptr - s);
        memcpy(dst, &end_addr, 4);
    }
    uint32_t parts[2];
    memcpy(parts, &val, 8);
    g_guest_ret_r1 = parts[1];
    g_has_guest_ret_r1 = 1;
    return parts[0];
}

uint32_t wrap_atoi(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *s = (const char*)G_PTR(r0);
    return s ? (uint32_t)atoi(s) : 0;
}

uint32_t wrap_atol(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *s = (const char*)G_PTR(r0);
    return s ? (uint32_t)atol(s) : 0;
}

uint32_t wrap_basename(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *path = (const char*)G_PTR(r0);
    if (!path) return 0;
    const char *last_slash = strrchr(path, '/');
    const char *last_bslash = strrchr(path, '\\');
    const char *p = path;
    if (last_slash && last_slash >= p) p = last_slash + 1;
    if (last_bslash && last_bslash >= p) p = last_bslash + 1;
    return r0 + (uint32_t)(p - path);
}

uint32_t wrap_strerror(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *msg = strerror((int)r0);
    if (!msg) msg = "Unknown error";
    char *dst = (char*)G_PTR(GUEST_STRERROR_ADDR);
    if (dst) {
        strncpy(dst, msg, GUEST_STRERROR_SIZE - 1);
        dst[GUEST_STRERROR_SIZE - 1] = '\0';
    }
    return GUEST_STRERROR_ADDR;
}

uint32_t wrap_strerror_r(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (r1 && r2) {
        const char *msg = strerror((int)r0);
        strncpy((char*)G_PTR(r1), msg ? msg : "Unknown error", r2);
    }
    return 0;
}

uint32_t wrap_strtok_r(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r1 || !r2) return 0;
    char *str = r0 ? (char*)G_PTR(r0) : NULL;
    const char *delim = (const char*)G_PTR(r1);
    uint32_t *save_ptr = (uint32_t*)G_PTR(r2);
    char *save = *save_ptr ? (char*)G_PTR(*save_ptr) : NULL;
    char *res = strtok_r(str, delim, &save);
    if (res) {
        *save_ptr = (uint32_t)((uint8_t*)save - img->mem);
        return (uint32_t)((uint8_t*)res - img->mem);
    }
    *save_ptr = 0;
    return 0;
}

/* Ctype */
uint32_t wrap_tolower(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { return (uint32_t)tolower((int)r0); }
uint32_t wrap_toupper(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { return (uint32_t)toupper((int)r0); }
uint32_t wrap_isalnum(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { return isalnum((int)r0) != 0; }
uint32_t wrap_isalpha(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { return isalpha((int)r0) != 0; }
uint32_t wrap_isdigit(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { return isdigit((int)r0) != 0; }
uint32_t wrap_isspace(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { return isspace((int)r0) != 0; }
uint32_t wrap_isxdigit(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { return isxdigit((int)r0) != 0; }
uint32_t wrap_ispunct(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { return ispunct((int)r0) != 0; }
uint32_t wrap_isupper(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { return isupper((int)r0) != 0; }
uint32_t wrap_islower(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { return islower((int)r0) != 0; }
uint32_t wrap_iscntrl(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) { return iscntrl((int)r0) != 0; }
