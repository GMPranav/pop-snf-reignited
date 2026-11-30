#include "libc_internal.h"
#include "engine/engine_layout.h"
#include <stdio.h>
#include <stdlib.h>

static elf32_image_t *s_qsort_img = NULL;

static int hud_zorder_compare(const void *a, const void *b) {
    uint32_t elemA = *(const uint32_t*)a;
    uint32_t elemB = *(const uint32_t*)b;
    if (!elemA || !elemB || elemA == elemB) return 0;
    if (!s_qsort_img || !s_qsort_img->mem) return 0;

    uint8_t *mem = s_qsort_img->mem;
    if (elemA + 0xa3 >= s_qsort_img->mem_size || elemB + 0xa3 >= s_qsort_img->mem_size) return 0;

    uint8_t zA = mem[elemA + 0xa3];
    uint8_t zB = mem[elemB + 0xa3];
    if (zA != zB) {
        return (zA < zB) ? -1 : 1;
    }

    // Tie-breaker: original engine compares index ascending (smaller index drawn first, larger index drawn on top)
    uint32_t idxA = *(uint32_t*)(mem + elemA);
    uint32_t idxB = *(uint32_t*)(mem + elemB);
    if (idxA != idxB) {
        return (idxA < idxB) ? -1 : 1;
    }
    return (elemA < elemB) ? -1 : 1;
}

static int render_cmp_643228(const void *a, const void *b) {
    const uint8_t *p0 = (const uint8_t*)a;
    const uint8_t *p1 = (const uint8_t*)b;
    uint16_t v2_0 = *(const uint16_t*)(p0 + 2);
    uint16_t v2_1 = *(const uint16_t*)(p1 + 2);
    if (v2_0 < v2_1) return 1;
    if (v2_0 > v2_1) return -1;

    uint32_t v8_0 = *(const uint32_t*)(p0 + 8);
    uint32_t v8_1 = *(const uint32_t*)(p1 + 8);
    if (v8_0 < v8_1) return -1;
    if (v8_0 > v8_1) return 1;

    float vf_0 = *(const float*)(p0 + 0x14);
    float vf_1 = *(const float*)(p1 + 0x14);
    if (vf_0 < vf_1) return -1;
    if (vf_0 > vf_1) return 1;

    uint32_t v4_0 = *(const uint32_t*)(p0 + 4);
    uint32_t v4_1 = *(const uint32_t*)(p1 + 4);
    if (v4_0 < v4_1) return -1;
    if (v4_0 > v4_1) return 1;

    uint32_t v10_0 = *(const uint32_t*)(p0 + 0x10);
    uint32_t v10_1 = *(const uint32_t*)(p1 + 0x10);
    if (v10_0 < v10_1) return -1;
    if (v10_0 == v10_1) return 0;
    return 1;
}

static int render_cmp_6432b0(const void *a, const void *b) {
    const uint8_t *p0 = (const uint8_t*)a;
    const uint8_t *p1 = (const uint8_t*)b;
    uint16_t v2_0 = *(const uint16_t*)(p0 + 2);
    uint16_t v2_1 = *(const uint16_t*)(p1 + 2);
    if (v2_0 < v2_1) return 1;
    if (v2_0 > v2_1) return -1;

    float vf_0 = *(const float*)(p0 + 0x14);
    float vf_1 = *(const float*)(p1 + 0x14);
    if (vf_0 < vf_1) return -1;
    if (vf_0 > vf_1) return 1;

    uint32_t v4_0 = *(const uint32_t*)(p0 + 4);
    uint32_t v4_1 = *(const uint32_t*)(p1 + 4);
    if (v4_0 < v4_1) return -1;
    if (v4_0 > v4_1) return 1;

    uint32_t v10_0 = *(const uint32_t*)(p0 + 0x10);
    uint32_t v10_1 = *(const uint32_t*)(p1 + 0x10);
    if (v10_0 < v10_1) return -1;
    if (v10_0 == v10_1) return 0;
    return 1;
}

static int render_cmp_643324(const void *a, const void *b) {
    const uint8_t *p0 = (const uint8_t*)a;
    const uint8_t *p1 = (const uint8_t*)b;
    uint16_t v2_0 = *(const uint16_t*)(p0 + 2);
    uint16_t v2_1 = *(const uint16_t*)(p1 + 2);
    if (v2_0 < v2_1) return 1;
    if (v2_0 > v2_1) return -1;

    float vf_0 = *(const float*)(p0 + 0x14);
    float vf_1 = *(const float*)(p1 + 0x14);
    if (vf_0 > vf_1) return -1;
    if (vf_0 < vf_1) return 1;

    uint32_t v4_0 = *(const uint32_t*)(p0 + 4);
    uint32_t v4_1 = *(const uint32_t*)(p1 + 4);
    if (v4_0 < v4_1) return -1;
    if (v4_0 > v4_1) return 1;

    uint32_t v10_0 = *(const uint32_t*)(p0 + 0x10);
    uint32_t v10_1 = *(const uint32_t*)(p1 + 0x10);
    if (v10_0 < v10_1) return -1;
    if (v10_0 == v10_1) return 0;
    return 1;
}

static int render_cmp_643398(const void *a, const void *b) {
    const uint8_t *p0 = (const uint8_t*)a;
    const uint8_t *p1 = (const uint8_t*)b;
    uint16_t v2_0 = *(const uint16_t*)(p0 + 2);
    uint16_t v2_1 = *(const uint16_t*)(p1 + 2);
    if (v2_0 < v2_1) return 1;
    if (v2_0 > v2_1) return -1;

    float vf_0 = *(const float*)(p0 + 0x14);
    float vf_1 = *(const float*)(p1 + 0x14);
    if (vf_0 < vf_1) return 1;
    if (vf_0 > vf_1) return -1;

    uint32_t v4_0 = *(const uint32_t*)(p0 + 4);
    uint32_t v4_1 = *(const uint32_t*)(p1 + 4);
    if (v4_0 < v4_1) return -1;
    if (v4_0 == v4_1) return 0;
    return 1;
}

static int render_cmp_6433f8(const void *a, const void *b) {
    const uint8_t *p0 = (const uint8_t*)a;
    const uint8_t *p1 = (const uint8_t*)b;
    uint16_t v2_0 = *(const uint16_t*)(p0 + 2);
    uint16_t v2_1 = *(const uint16_t*)(p1 + 2);
    if (v2_0 < v2_1) return 1;
    if (v2_0 > v2_1) return -1;

    uint32_t v4_0 = *(const uint32_t*)(p0 + 4);
    uint32_t v4_1 = *(const uint32_t*)(p1 + 4);
    if (v4_0 < v4_1) return -1;
    if (v4_0 == v4_1) return 0;
    return 1;
}

static int render_cmp_643438(const void *a, const void *b) {
    const uint8_t *p0 = (const uint8_t*)a;
    const uint8_t *p1 = (const uint8_t*)b;
    float vf_0 = *(const float*)p0;
    float vf_1 = *(const float*)p1;
    if (vf_0 > vf_1) return 1;
    if (vf_0 < vf_1) return -1;

    uint32_t v4_0 = *(const uint32_t*)(p0 + 4);
    uint32_t v4_1 = *(const uint32_t*)(p1 + 4);
    if (v4_0 < v4_1) return -1;
    if (v4_0 == v4_1) return 0;
    return 1;
}

static int render_cmp_66a45c(const void *a, const void *b) {
    if (!s_qsort_img || !s_qsort_img->mem) return 0;
    uint8_t *mem = s_qsort_img->mem;
    uint32_t ptrA = *(const uint32_t*)a;
    uint32_t ptrB = *(const uint32_t*)b;
    if (!ptrA || !ptrB || ptrA == ptrB) return 0;
    if (ptrA + 0x164 >= s_qsort_img->mem_size || ptrB + 0x164 >= s_qsort_img->mem_size) return 0;

    float s15_A = *(const float*)(mem + ptrA + 0x15c);
    float s14_A = *(const float*)(mem + ptrA + 0x160);
    float diff_A = s14_A - s15_A;

    float s15_B = *(const float*)(mem + ptrB + 0x15c);
    float s13_B = *(const float*)(mem + ptrB + 0x160);
    float diff_B = s13_B - s15_B;

    if (diff_A < diff_B) return -1;
    return 1;
}

static int render_cmp_65f200(const void *a, const void *b) {
    if (!s_qsort_img || !s_qsort_img->mem) return 0;
    uint8_t *mem = s_qsort_img->mem;
    uint32_t ptrA = *(const uint32_t*)a;
    uint32_t ptrB = *(const uint32_t*)b;
    if (!ptrA || !ptrB || ptrA == ptrB) return 0;
    if (ptrA + 0x180 >= s_qsort_img->mem_size || ptrB + 0x180 >= s_qsort_img->mem_size) return 0;

    uint32_t r2 = *(const uint32_t*)(mem + ptrA + 0x178);
    uint32_t r3 = *(const uint32_t*)(mem + ptrB + 0x178);
    if (!r2 || !r3 || r2 + 0x1c >= s_qsort_img->mem_size || r3 + 0x1c >= s_qsort_img->mem_size) return 0;

    uint32_t r2_c = *(const uint32_t*)(mem + r2 + 0xc);
    uint32_t r3_c = *(const uint32_t*)(mem + r3 + 0xc);
    if (!r2_c || !r3_c || r2_c + 0x1c >= s_qsort_img->mem_size || r3_c + 0x1c >= s_qsort_img->mem_size) return 0;

    uint32_t r1 = *(const uint32_t*)(mem + r2_c + 8);
    uint32_t r0 = *(const uint32_t*)(mem + r2_c + 0x18);
    uint32_t r3_8 = *(const uint32_t*)(mem + r3_c + 8);
    uint32_t r2_18 = *(const uint32_t*)(mem + r3_c + 0x18);

    if (r1 & 1) {
        if (!(r3_8 & 1)) return -1;
    } else {
        if (r3_8 & 1) return 1;
    }

    if (r0 < r2_18) return 1;
    if (r0 == r2_18) return 0;
    return -1;
}

static int render_cmp_5e8a1c(const void *a, const void *b) {
    if (!s_qsort_img || !s_qsort_img->mem) return 0;
    uint8_t *mem = s_qsort_img->mem;
    uint32_t r3 = *(const uint32_t*)a;
    uint32_t r2 = *(const uint32_t*)b;
    if (!r3 || !r2 || r3 + 0x90 >= s_qsort_img->mem_size || r2 + 0x90 >= s_qsort_img->mem_size) return 0;

    uint8_t p0_8e = mem[r3 + 0x8e];
    uint8_t p1_8e = mem[r2 + 0x8e];
    if (p0_8e < p1_8e) return -1;
    if (p0_8e > p1_8e) return 1;

    uint8_t p0_8c = mem[r3 + 0x8c];
    uint8_t p1_8c = mem[r2 + 0x8c];
    if (p0_8c < p1_8c) return 1;
    if (p0_8c > p1_8c) return -1;

    uint32_t p0_0c = *(const uint32_t*)(mem + r3 + 0xc);
    uint32_t p1_0c = *(const uint32_t*)(mem + r2 + 0xc);
    if (p0_0c < p1_0c) return -1;
    if (p0_0c > p1_0c) return 1;
    return 0;
}

static int render_cmp_797d38(const void *a, const void *b) {
    const uint8_t *p0 = (const uint8_t*)a;
    const uint8_t *p1 = (const uint8_t*)b;
    float dist_a = *(const float*)(p0 + 4);
    float dist_b = *(const float*)(p1 + 4);
    if (dist_a > dist_b) return 1;
    if (dist_a < dist_b) return -1;
    return 0;
}

static int generic_default_compare(const void *a, const void *b) {
    uint32_t valA = *(const uint32_t*)a;
    uint32_t valB = *(const uint32_t*)b;
    if (valA < valB) return -1;
    if (valA > valB) return 1;
    return 0;
}

/* -----------------------------------------------------------------------
 * qsort dispatch: native implementation of engine comparators.
 *
 * NOTE ON HARDCODED COMPARATOR ADDRESSES:
 * The Android libS3DClient.so binary invokes qsort() with internal static
 * comparator functions that lack exported symbols. Running these comparators
 * via Dynarmic ARM execution would incur severe context-switching overhead
 * (hundreds of JIT roundtrips per sort). Therefore, the comparator logic
 * was reverse-engineered and re-implemented in native C:
 *   - 0x610ba8 / HUDTree::SortElementsByZOrderFunc: HUD element z-ordering
 *   - 0x66a45c, 0x65f200, 0x5e8a1c, 0x797d38: Render/particle layer ordering
 *   - 0x643228 .. 0x643438: 32-byte spatial node sorting
 * If an unrecognized comparator is encountered, an unhandled warning is logged
 * with element hex dump, and generic_default_compare is used as a fallback.
 * ----------------------------------------------------------------------- */
uint32_t wrap_qsort(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (!r0 || r1 <= 1 || r2 == 0) return 0;
    if (r0 + r1 * r2 > img->mem_size) return 0;

    static uint32_t s_sym_hud_sort = 0;
    if (!s_sym_hud_sort) {
        s_sym_hud_sort = elf32_lookup_symbol(img, "_ZN7Pandora10EngineCore7HUDTree24SortElementsByZOrderFuncEPKvS3_");
    }

    uint32_t target_r3 = (r3 & ~1u);
    if (target_r3 >= GUEST_MODULE_BASE) {
        target_r3 -= GUEST_MODULE_BASE;
    }

    if (r2 == 4) {
        if (target_r3 == ENGINE_RVA_CMP_HUD_ZORDER || (s_sym_hud_sort && (r3 & ~1u) == (s_sym_hud_sort & ~1u))) {
            s_qsort_img = img;
            qsort(img->mem + r0, r1, r2, hud_zorder_compare);
            return 0;
        }
        if (target_r3 == ENGINE_RVA_CMP_66A45C) {
            s_qsort_img = img;
            qsort(img->mem + r0, r1, r2, render_cmp_66a45c);
            return 0;
        }
        if (target_r3 == ENGINE_RVA_CMP_65F200) {
            s_qsort_img = img;
            qsort(img->mem + r0, r1, r2, render_cmp_65f200);
            return 0;
        }
        if (target_r3 == ENGINE_RVA_CMP_5E8A1C) {
            s_qsort_img = img;
            qsort(img->mem + r0, r1, r2, render_cmp_5e8a1c);
            return 0;
        }
    }

    if (r2 == 8) {
        if (target_r3 == ENGINE_RVA_CMP_797D38) {
            qsort(img->mem + r0, r1, r2, render_cmp_797d38);
            return 0;
        }
    }

    if (r2 == 32) {
        if (target_r3 == ENGINE_RVA_CMP_643228) { qsort(img->mem + r0, r1, r2, render_cmp_643228); return 0; }
        if (target_r3 == ENGINE_RVA_CMP_6432B0) { qsort(img->mem + r0, r1, r2, render_cmp_6432b0); return 0; }
        if (target_r3 == ENGINE_RVA_CMP_643324) { qsort(img->mem + r0, r1, r2, render_cmp_643324); return 0; }
        if (target_r3 == ENGINE_RVA_CMP_643398) { qsort(img->mem + r0, r1, r2, render_cmp_643398); return 0; }
        if (target_r3 == ENGINE_RVA_CMP_6433F8) { qsort(img->mem + r0, r1, r2, render_cmp_6433f8); return 0; }
        if (target_r3 == ENGINE_RVA_CMP_643438) { qsort(img->mem + r0, r1, r2, render_cmp_643438); return 0; }
    }

    if (s_libc_debug_mode) {
        static int s_unhandled_cmp_cnt = 0;
        if (s_unhandled_cmp_cnt++ < 20) {
            fprintf(stderr, "[TRANSLATOR WARNING] qsort unhandled comparator r3=0x%08X (target=0x%06X, count=%u, size=%u) lr=0x%08X - sorting with generic fallback\n",
                    r3, target_r3, r1, r2, g_guest_lr);
            uint32_t dump_len = (r2 < 32) ? r2 : 32;
            if (r0 + dump_len <= img->mem_size) {
                fprintf(stderr, "  first element bytes:");
                for (uint32_t i = 0; i < dump_len; ++i) {
                    fprintf(stderr, " %02X", img->mem[r0 + i]);
                }
                fprintf(stderr, "\n");
            }
        }
    }
    if (r2 >= 4) {
        qsort(img->mem + r0, r1, r2, generic_default_compare);
    }
    return 0;
}
