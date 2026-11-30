#include "libc_internal.h"
#include "engine/engine_layout.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Segregated Free-List Heap allocator (GUEST_HEAP_BASE to g_heap_max)
 *
 * Block header (16 bytes, 16-byte aligned):
 *   uint32_t size      payload capacity in bytes (multiple of 16)
 *   uint32_t magic     HEAP_BLOCK_MAGIC (allocated) or HEAP_FREE_MAGIC (free)
 *   uint32_t next      free-list link (0 when allocated)
 *   uint32_t owner_lr  guest lr that allocated this block (valid only while
 *                      the block is allocated; meaningless on a free block).
 *                      Used solely for the per-call-site leak report below.
 *
 * Physical adjacency: because all blocks are bump-allocated contiguously and
 * splits preserve adjacency, the block immediately after blk at addr A is
 * always at A + 16 + blk->size, provided that address is < g_heap_cur.
 * We use this to forward-coalesce on free without any stored "next" pointer.
 */
static uint32_t g_heap_cur = GUEST_HEAP_BASE;
static uint32_t g_heap_max = GUEST_MEMORY_SIZE - GUEST_STACK_RESERVE;
#define NUM_HEAP_BINS 28
static uint32_t g_free_bins[NUM_HEAP_BINS];

/* (Re)initializes the heap for an image: everything from GUEST_HEAP_BASE up to the stack reserve. */
void bridge_libc_init_heap(elf32_image_t *img) {
    if (!img) return;
    g_heap_cur = GUEST_HEAP_BASE;
    memset(g_free_bins, 0, sizeof(g_free_bins));
    if (img->mem_size > GUEST_STACK_RESERVE + GUEST_HEAP_BASE) {
        g_heap_max = img->mem_size - GUEST_STACK_RESERVE;
    }
}

/* Allocation accounting - printed periodically to diagnose leaks */
static uint64_t g_acc_malloc_calls  = 0;
static uint64_t g_acc_malloc_bytes  = 0;
static uint64_t g_acc_free_calls    = 0;
static uint64_t g_acc_free_bytes    = 0;
static uint64_t g_acc_mmap_bytes    = 0;
static uint64_t g_acc_munmap_bytes  = 0;

/* Print alloc summary - call periodically */
static void print_alloc_summary(void) {
    int64_t net_malloc = (int64_t)(g_acc_malloc_bytes - g_acc_free_bytes);
    int64_t net_mmap   = (int64_t)(g_acc_mmap_bytes   - g_acc_munmap_bytes);
    uint32_t bump_mb   = (g_heap_cur - GUEST_HEAP_BASE) >> 20;
    fprintf(stderr,
        "[MEM] malloc=%lluk free=%lluk (net=%lldk) mmap=%lluk munmap=%lluk (net=%lldk) bump=%uMB\n",
        (unsigned long long)(g_acc_malloc_bytes  >> 10),
        (unsigned long long)(g_acc_free_bytes    >> 10),
        (long long)(net_malloc >> 10),
        (unsigned long long)(g_acc_mmap_bytes    >> 10),
        (unsigned long long)(g_acc_munmap_bytes  >> 10),
        (long long)(net_mmap   >> 10),
        bump_mb);
}

void bridge_libc_dump_mem_report(void) {
    if (s_libc_debug_mode) {
        print_alloc_summary();
    }
}

/* --- Per-call-site leak tracking -----------------------------------------
 * Every live (unfreed) heap block remembers the guest link-register value
 * (g_guest_lr) of the call that allocated it, stashed in the block header's
 * owner_lr field. This table aggregates live count/bytes per lr so a leak
 * can be attributed to a call-site without needing guest symbols - dump the
 * top offenders and addr2line/objdump the printed lr against the guest .so.
 */
#define LR_TABLE_SIZE 4096

typedef struct {
    uint32_t lr;          /* 0 until first use of this slot */
    uint32_t live_count;
    uint64_t live_bytes;
    uint64_t total_calls;  /* all-time allocations from this site; 0 = empty slot */
    uint64_t total_bytes;  /* all-time bytes EVER allocated here - never decremented
                             * on free, unlike live_bytes. A site with huge total_bytes
                             * but small live_bytes allocates-and-frees constantly: that
                             * churn is exactly what fragments the heap without ever
                             * showing up as a "leak" in the live-bytes ranking. */
    uint32_t first_scene;  /* g_ctx_scene the FIRST time this lr ever allocated */
    uint32_t first_game;   /* g_ctx_game  at that same moment */
    uint32_t first_frame;  /* g_ctx_frame at that same moment */
} lr_stat_t;

static lr_stat_t g_lr_stats[LR_TABLE_SIZE];

/* Open-addressing (linear probe from hash) find-or-insert. total_calls==0
 * marks an empty slot, so lr==0 is a perfectly valid key. Returns -1 only
 * if the table is completely full (LR_TABLE_SIZE distinct call sites), in which
 * case that site's allocations simply won't be individually attributed. */
static int lr_stat_find_or_insert(uint32_t lr) {
    uint32_t h = (lr ^ (lr >> 15)) % LR_TABLE_SIZE;
    for (uint32_t i = 0; i < LR_TABLE_SIZE; ++i) {
        uint32_t idx = (h + i) % LR_TABLE_SIZE;
        if (g_lr_stats[idx].total_calls == 0) {
            g_lr_stats[idx].lr           = lr;
            g_lr_stats[idx].first_scene  = g_ctx_scene;
            g_lr_stats[idx].first_game   = g_ctx_game;
            g_lr_stats[idx].first_frame  = g_ctx_frame;
            return (int)idx;
        }
        if (g_lr_stats[idx].lr == lr) return (int)idx;
    }
    return -1;
}

static void lr_track_alloc(uint32_t lr, uint32_t size) {
    if (!s_libc_debug_mode) return;
    int slot = lr_stat_find_or_insert(lr);
    if (slot < 0) return;
    g_lr_stats[slot].live_count++;
    g_lr_stats[slot].live_bytes  += size;
    g_lr_stats[slot].total_calls++;
    g_lr_stats[slot].total_bytes += size;
}

static void lr_track_free(uint32_t lr, uint32_t size) {
    if (!s_libc_debug_mode) return;
    uint32_t h = (lr ^ (lr >> 15)) % LR_TABLE_SIZE;
    for (uint32_t i = 0; i < LR_TABLE_SIZE; ++i) {
        uint32_t idx = (h + i) % LR_TABLE_SIZE;
        if (g_lr_stats[idx].total_calls == 0) return; /* never tracked - nothing to do */
        if (g_lr_stats[idx].lr == lr) {
            if (g_lr_stats[idx].live_count > 0) g_lr_stats[idx].live_count--;
            if (g_lr_stats[idx].live_bytes >= size) g_lr_stats[idx].live_bytes -= size;
            else g_lr_stats[idx].live_bytes = 0;
            return;
        }
    }
}

void bridge_libc_dump_leak_report(int top_n) {
    if (!s_libc_debug_mode) return;
    int idx[LR_TABLE_SIZE];
    int n = 0;
    for (int i = 0; i < LR_TABLE_SIZE; ++i) {
        if (g_lr_stats[i].total_calls > 0) idx[n++] = i;
    }
    if (top_n > n) top_n = n;
    /* Partial selection sort - top_n is small. */
    for (int i = 0; i < top_n; ++i) {
        int best = i;
        for (int j = i + 1; j < n; ++j) {
            if (g_lr_stats[idx[j]].live_bytes > g_lr_stats[idx[best]].live_bytes) best = j;
        }
        int tmp = idx[i]; idx[i] = idx[best]; idx[best] = tmp;
    }
    fprintf(stderr, "[MEM] Top %d live allocation call-site(s) by unfreed bytes (of %d tracked):\n", top_n, n);
    for (int i = 0; i < top_n; ++i) {
        lr_stat_t *s = &g_lr_stats[idx[i]];
        fprintf(stderr, "  lr=0x%08X  live=%u allocs, %llu KB live  (%llu total calls this run)"
                        "  first_seen=(frame=%u scene=0x%08X game=0x%08X)\n",
                s->lr, s->live_count,
                (unsigned long long)(s->live_bytes >> 10),
                (unsigned long long)s->total_calls,
                s->first_frame, s->first_scene, s->first_game);
    }
}

/* A site with huge total_bytes but small live_bytes allocates-and-frees
 * constantly without ever leaking - invisible to dump_leak_report (which
 * sorts by live bytes) no matter how much churn it's responsible for. That
 * churn is exactly what fragments a segregated free-list heap: memory gets
 * freed correctly but into pieces the wrong size for whatever comes next.
 * This ranks by gross bytes-ever-allocated instead, to surface it. */
void bridge_libc_dump_churn_report(int top_n) {
    if (!s_libc_debug_mode) return;
    int idx[LR_TABLE_SIZE];
    int n = 0;
    for (int i = 0; i < LR_TABLE_SIZE; ++i) {
        if (g_lr_stats[i].total_calls > 0) idx[n++] = i;
    }
    if (top_n > n) top_n = n;
    for (int i = 0; i < top_n; ++i) {
        int best = i;
        for (int j = i + 1; j < n; ++j) {
            if (g_lr_stats[idx[j]].total_bytes > g_lr_stats[idx[best]].total_bytes) best = j;
        }
        int tmp = idx[i]; idx[i] = idx[best]; idx[best] = tmp;
    }
    fprintf(stderr, "[MEM] Top %d allocation call-site(s) by total throughput (of %d tracked):\n", top_n, n);
    for (int i = 0; i < top_n; ++i) {
        lr_stat_t *s = &g_lr_stats[idx[i]];
        fprintf(stderr, "  lr=0x%08X  %llu KB EVER allocated (%llu calls), only %llu KB (%u allocs) still live"
                        "  first_seen=(frame=%u scene=0x%08X game=0x%08X)\n",
                s->lr,
                (unsigned long long)(s->total_bytes >> 10),
                (unsigned long long)s->total_calls,
                (unsigned long long)(s->live_bytes >> 10), s->live_count,
                s->first_frame, s->first_scene, s->first_game);
    }
}

#define HEAP_BLOCK_MAGIC 0x5333444Du  /* 'S3DM' - allocated */
#define HEAP_FREE_MAGIC  0x46524545u  /* 'FREE' - on free list  */
#define HEAP_MIN_SIZE    16u

typedef struct {
    uint32_t prev_size; /* payload capacity of physically preceding block (0 if at base) */
    uint32_t size;      /* payload capacity of this block (always multiple of 16) */
    uint32_t magic;     /* HEAP_BLOCK_MAGIC or HEAP_FREE_MAGIC */
    uint32_t owner_lr;  /* guest lr that allocated this block */
} guest_block_t;

/* When a block is free (magic == HEAP_FREE_MAGIC), its payload (at blk_addr + 16)
 * holds doubly-linked free list pointers and a boundary tag footer:
 *   [blk_addr + 16 + 0]: uint32_t next;
 *   [blk_addr + 16 + 4]: uint32_t prev;
 *   ...
 *   [blk_addr + 16 + size - 4]: uint32_t footer_size (matches blk->size)
 */
typedef struct {
    uint32_t next;
    uint32_t prev;
} guest_free_node_t;


static int get_bin_index(uint32_t size) {
    if (size <= 16) return 0;
    int idx = 0;
    uint32_t s = (size - 1) >> 4;
    while (s > 0 && idx < NUM_HEAP_BINS - 1) { s >>= 1; idx++; }
    return idx;
}

static void heap_insert(uint32_t blk_addr, elf32_image_t *img) {
    guest_block_t *blk = (guest_block_t*)G_PTR(blk_addr);
    if (!blk) return;
    blk->magic = HEAP_FREE_MAGIC;

    /* Write boundary tag footer at the tail of free payload */
    *(uint32_t*)G_PTR(blk_addr + 16 + blk->size - 4) = blk->size;

    int b = get_bin_index(blk->size);
    guest_free_node_t *node = (guest_free_node_t*)G_PTR(blk_addr + 16);
    if (!node) return;
    node->next = g_free_bins[b];
    node->prev = 0;

    if (g_free_bins[b]) {
        guest_free_node_t *head = (guest_free_node_t*)G_PTR(g_free_bins[b] + 16);
        if (head) head->prev = blk_addr;
    }
    g_free_bins[b] = blk_addr;
}

static void heap_unlink(uint32_t blk_addr, elf32_image_t *img) {
    guest_block_t *blk = (guest_block_t*)G_PTR(blk_addr);
    if (!blk) return;
    int b = get_bin_index(blk->size);
    guest_free_node_t *node = (guest_free_node_t*)G_PTR(blk_addr + 16);
    if (!node) return;

    if (node->prev) {
        guest_free_node_t *prev_node = (guest_free_node_t*)G_PTR(node->prev + 16);
        if (prev_node) prev_node->next = node->next;
    } else if (g_free_bins[b] == blk_addr) {
        g_free_bins[b] = node->next;
    }

    if (node->next) {
        guest_free_node_t *next_node = (guest_free_node_t*)G_PTR(node->next + 16);
        if (next_node) next_node->prev = node->prev;
    }

    node->next = 0;
    node->prev = 0;
}

uint32_t guest_malloc(elf32_image_t *img, uint32_t size, uint32_t caller_lr) {
    if (size == 0) size = 1;
    if (!caller_lr) caller_lr = g_guest_lr;
    uint32_t needed = (size + 15u) & ~15u;
    int bin = get_bin_index(needed);

    /* Search free bins for a matching segregated block */
    for (int b = bin; b < NUM_HEAP_BINS; ++b) {
        uint32_t blk_addr = g_free_bins[b];
        int limit = 5000;
        while (blk_addr && limit-- > 0) {
            guest_block_t *blk = (guest_block_t*)G_PTR(blk_addr);
            guest_free_node_t *node = (guest_free_node_t*)G_PTR(blk_addr + 16);
            if (!blk || blk->magic != HEAP_FREE_MAGIC || !node) {
                blk_addr = node ? node->next : 0;
                continue;
            }

            uint32_t next_addr = node->next;

            if (blk->size >= needed) {
                heap_unlink(blk_addr, img);

                /* Split if remainder >= 32 bytes (16-byte header + 16-byte min payload) */
                if (blk->size >= needed + 32) {
                    uint32_t rem_addr = blk_addr + 16 + needed;
                    uint32_t rem_size = blk->size - needed - 16;
                    guest_block_t *rem = (guest_block_t*)G_PTR(rem_addr);
                    if (rem) {
                        rem->prev_size = needed;
                        rem->size      = rem_size;
                        rem->magic     = HEAP_FREE_MAGIC;
                        rem->owner_lr  = 0;

                        uint32_t after_rem = rem_addr + 16 + rem_size;
                        if (after_rem < g_heap_cur) {
                            guest_block_t *after_blk = (guest_block_t*)G_PTR(after_rem);
                            if (after_blk) after_blk->prev_size = rem_size;
                        }

                        heap_insert(rem_addr, img);
                        blk->size = needed;
                    }
                } else {
                    /* Not split: update following block's prev_size */
                    uint32_t after_blk_addr = blk_addr + 16 + blk->size;
                    if (after_blk_addr < g_heap_cur) {
                        guest_block_t *after_blk = (guest_block_t*)G_PTR(after_blk_addr);
                        if (after_blk) after_blk->prev_size = blk->size;
                    }
                }

                blk->magic = HEAP_BLOCK_MAGIC;
                blk->owner_lr = caller_lr;
                lr_track_alloc(caller_lr, blk->size);
                return blk_addr + 16;
            }

            blk_addr = next_addr;
        }
    }

    /* Allocate fresh block from the bump pointer arena */
    uint32_t total = 16 + needed;
    if (g_heap_cur + total > g_heap_max) {
        static time_t s_last_oom_print = 0;
        time_t now = time(NULL);
        if (now != s_last_oom_print) {
            s_last_oom_print = now;
            uint32_t used_mb = (g_heap_cur - GUEST_HEAP_BASE) >> 20;
            uint32_t free_mb = (g_heap_max - g_heap_cur) >> 20;
            uint32_t free_total = 0;
            for (int b2 = 0; b2 < NUM_HEAP_BINS; ++b2) {
                uint32_t fa = g_free_bins[b2];
                int limit2 = 2000;
                while (fa && limit2-- > 0) {
                    guest_block_t *fb = (guest_block_t*)G_PTR(fa);
                    guest_free_node_t *fn = (guest_free_node_t*)G_PTR(fa + 16);
                    if (!fb || fb->magic != HEAP_FREE_MAGIC || !fn) break;
                    free_total += fb->size;
                    fa = fn->next;
                }
            }
            fprintf(stderr, "[-] guest heap OOM: req=%u lr=0x%08X bump_used=%uMB bump_free=%uMB freelist_bytes=%u"
                            "  ctx=(frame=%u scene=0x%08X game=0x%08X)\n",
                    size, caller_lr, used_mb, free_mb, free_total,
                    g_ctx_frame, g_ctx_scene, g_ctx_game);
            bridge_libc_dump_leak_report(20);
            bridge_libc_dump_churn_report(20);
        }
        return 0;
    }

    uint32_t blk_addr = g_heap_cur;
    g_heap_cur += total;

    guest_block_t *blk = (guest_block_t*)G_PTR(blk_addr);
    /* blk->prev_size was initialized by preceding block (or 0 at base) */
    blk->size     = needed;
    blk->magic    = HEAP_BLOCK_MAGIC;
    blk->owner_lr = caller_lr;

    /* Initialize the next block's prev_size at new g_heap_cur */
    if (g_heap_cur + sizeof(guest_block_t) <= g_heap_max) {
        guest_block_t *next_blk = (guest_block_t*)G_PTR(g_heap_cur);
        if (next_blk) next_blk->prev_size = needed;
    }

    lr_track_alloc(caller_lr, blk->size);
    return blk_addr + 16;
}

uint32_t guest_free(elf32_image_t *img, uint32_t addr) {
    if (!addr || addr < GUEST_HEAP_BASE + 16 || addr >= g_heap_max) return 0;
    uint32_t blk_addr = addr - 16;
    guest_block_t *blk = (guest_block_t*)G_PTR(blk_addr);
    if (!blk || blk->magic != HEAP_BLOCK_MAGIC) return 0;

    uint32_t freed_size = blk->size;
    lr_track_free(blk->owner_lr, freed_size);
    g_acc_free_bytes += freed_size;
    blk->magic = HEAP_FREE_MAGIC;

    /* Forward-coalesce with contiguous free physical neighbors ahead */
    uint32_t next_addr;
    while ((next_addr = blk_addr + 16 + blk->size) < g_heap_cur) {
        guest_block_t *nx = (guest_block_t*)G_PTR(next_addr);
        if (!nx || nx->magic != HEAP_FREE_MAGIC) break;
        heap_unlink(next_addr, img);
        blk->size += 16 + nx->size;
        memset(nx, 0, sizeof(guest_block_t));
    }

    /* Backward-coalesce with contiguous free physical neighbor behind */
    if (blk->prev_size >= HEAP_MIN_SIZE) {
        uint32_t prev_addr = blk_addr - 16 - blk->prev_size;
        if (prev_addr >= GUEST_HEAP_BASE) {
            guest_block_t *pr = (guest_block_t*)G_PTR(prev_addr);
            if (pr && pr->magic == HEAP_FREE_MAGIC && pr->size == blk->prev_size) {
                heap_unlink(prev_addr, img);
                pr->size += 16 + blk->size;
                memset(blk, 0, sizeof(guest_block_t));
                blk_addr = prev_addr;
                blk = pr;
            }
        }
    }

    /* Reclaim trailing space if coalesced block reaches top of heap */
    if (blk_addr + 16 + blk->size >= g_heap_cur) {
        /* Shrink g_heap_cur directly - memory returned to bump pool */
        g_heap_cur = blk_addr;
        memset(blk, 0, sizeof(guest_block_t));
    } else {
        /* Not at top of heap: update following block's prev_size tag and insert into free bin */
        uint32_t after_addr = blk_addr + 16 + blk->size;
        guest_block_t *after_blk = (guest_block_t*)G_PTR(after_addr);
        if (after_blk) after_blk->prev_size = blk->size;

        heap_insert(blk_addr, img);
    }

    return freed_size;
}

/* Resolve real caller return-address for leak-attribution and profiling.
 * In libS3DClient.so, ENGINE_RVA_ALLOC_WRAPPER_RET is the return address inside the engine's
 * inlined memory allocation wrapper (Pandora::EngineCore::Memory::Alloc / operator new).
 * When allocations are funneled through this wrapper, we reach up one stack frame
 * to [sp + 4] to attribute the allocation to the actual calling game subsystem. */
static inline uint32_t resolve_caller_lr(elf32_image_t *img, uint32_t sp) {
    uint32_t lr = g_guest_lr;
    if (lr == GUEST_MODULE_BASE + ENGINE_RVA_ALLOC_WRAPPER_RET && sp && sp + 4 < img->mem_size) {
        uint32_t parent = *(uint32_t*)(img->mem + sp + 4);
        if (parent >= GUEST_MODULE_BASE && parent < GUEST_MODULE_BASE + img->mem_size) {
            lr = parent;
        }
    }
    return lr;
}

uint32_t guest_realloc(elf32_image_t *img, uint32_t addr, uint32_t new_size, uint32_t caller_lr) {
    if (!caller_lr) caller_lr = g_guest_lr;
    if (addr == 0) return guest_malloc(img, new_size, caller_lr);
    if (new_size == 0) {
        guest_free(img, addr);
        return 0;
    }
    uint32_t blk_addr = addr - 16;
    guest_block_t *blk = (guest_block_t*)G_PTR(blk_addr);
    if (!blk || blk->magic != HEAP_BLOCK_MAGIC) {
        return guest_malloc(img, new_size, caller_lr);
    }
    uint32_t needed = (new_size + 15u) & ~15u;
    if (needed <= blk->size) {
        return addr; /* Already large enough */
    }

    /* Case A: block is at the top of the heap - expand g_heap_cur in-place */
    if (blk_addr + 16 + blk->size == g_heap_cur) {
        uint32_t extra = needed - blk->size;
        if (g_heap_cur + extra <= g_heap_max) {
            g_heap_cur += extra;
            lr_track_free(blk->owner_lr, blk->size);
            blk->size = needed;
            blk->owner_lr = caller_lr;
            lr_track_alloc(caller_lr, blk->size);
            if (g_heap_cur + sizeof(guest_block_t) <= g_heap_max) {
                guest_block_t *next_blk = (guest_block_t*)G_PTR(g_heap_cur);
                if (next_blk) next_blk->prev_size = needed;
            }
            return addr;
        }
    }

    /* Case B: block is followed by a contiguous free block large enough */
    uint32_t next_addr = blk_addr + 16 + blk->size;
    if (next_addr < g_heap_cur) {
        guest_block_t *nx = (guest_block_t*)G_PTR(next_addr);
        if (nx && nx->magic == HEAP_FREE_MAGIC && (blk->size + 16 + nx->size >= needed)) {
            heap_unlink(next_addr, img);
            uint32_t total_avail = blk->size + 16 + nx->size;
            lr_track_free(blk->owner_lr, blk->size);

            if (total_avail >= needed + 32) {
                blk->size = needed;
                uint32_t rem_addr = blk_addr + 16 + needed;
                uint32_t rem_size = total_avail - needed - 16;
                guest_block_t *rem = (guest_block_t*)G_PTR(rem_addr);
                rem->prev_size = needed;
                rem->size      = rem_size;
                rem->magic     = HEAP_FREE_MAGIC;
                rem->owner_lr  = 0;

                uint32_t after_rem = rem_addr + 16 + rem_size;
                if (after_rem < g_heap_cur) {
                    guest_block_t *af = (guest_block_t*)G_PTR(after_rem);
                    if (af) af->prev_size = rem_size;
                }
                heap_insert(rem_addr, img);
            } else {
                blk->size = total_avail;
                uint32_t after_blk = blk_addr + 16 + blk->size;
                if (after_blk < g_heap_cur) {
                    guest_block_t *af = (guest_block_t*)G_PTR(after_blk);
                    if (af) af->prev_size = blk->size;
                }
            }

            blk->owner_lr = caller_lr;
            lr_track_alloc(caller_lr, blk->size);
            return addr;
        }
    }

    /* Case C: general realloc */
    uint32_t new_addr = guest_malloc(img, new_size, caller_lr);
    void *dst = G_PTR(new_addr);
    void *src = G_PTR(addr);
    if (dst && src) {
        memcpy(dst, src, blk->size);
        guest_free(img, addr);
    }
    return new_addr;
}

uint32_t guest_calloc(elf32_image_t *img, uint32_t num, uint32_t size, uint32_t caller_lr) {
    if (size && num > UINT32_MAX / size) return 0;
    uint32_t total = num * size;
    uint32_t addr = guest_malloc(img, total, caller_lr);
    void *p = G_PTR(addr);
    if (p) {
        memset(p, 0, total);
    }
    return addr;
}

uint32_t guest_memalign(elf32_image_t *img, uint32_t alignment, uint32_t size, uint32_t caller_lr) {
    if (!caller_lr) caller_lr = g_guest_lr;
    if (size == 0) return 0;
    if (alignment <= 16) {
        return guest_malloc(img, size, caller_lr);
    }
    // Round alignment up to next power of 2 if needed
    if ((alignment & (alignment - 1)) != 0) {
        uint32_t a = 16;
        while (a < alignment) a <<= 1;
        alignment = a;
    }

    uint32_t needed = (size + 15u) & ~15u;
    if (needed < HEAP_MIN_SIZE) needed = HEAP_MIN_SIZE;

    // Over-allocate to ensure an aligned payload pointer with preceding 16-byte block header
    uint32_t alloc_extra = alignment + 32;
    uint32_t raw_addr = guest_malloc(img, needed + alloc_extra, caller_lr);
    if (!raw_addr) return 0;

    uint32_t raw_payload = raw_addr;
    uint32_t aligned_payload = (raw_payload + alignment - 1) & ~(alignment - 1);

    if (aligned_payload == raw_payload) {
        return aligned_payload;
    }

    uint32_t gap = aligned_payload - raw_payload;
    if (gap < 32) {
        aligned_payload += alignment;
        gap = aligned_payload - raw_payload;
    }

    uint32_t raw_blk_addr = raw_payload - 16;
    guest_block_t *raw_blk = (guest_block_t*)G_PTR(raw_blk_addr);
    uint32_t new_blk_addr = aligned_payload - 16;

    guest_block_t *lead_blk = raw_blk;
    uint32_t lead_size = gap - 16;
    lead_blk->size = lead_size;
    lead_blk->magic = HEAP_FREE_MAGIC;
    lead_blk->owner_lr = 0;
    lr_track_free(caller_lr, gap);

    guest_block_t *new_blk = (guest_block_t*)G_PTR(new_blk_addr);
    new_blk->prev_size = lead_size;
    new_blk->size = raw_blk->size - gap;
    new_blk->magic = HEAP_BLOCK_MAGIC;
    new_blk->owner_lr = caller_lr;

    uint32_t after_new = new_blk_addr + 16 + new_blk->size;
    if (after_new < g_heap_cur) {
        guest_block_t *af = (guest_block_t*)G_PTR(after_new);
        if (af) af->prev_size = new_blk->size;
    }

    heap_insert(raw_blk_addr, img);
    return aligned_payload;
}

uint32_t wrap_malloc(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    uint32_t caller_lr = resolve_caller_lr(img, sp);
    if (r0 >= 1000000 && s_libc_debug_mode) {
        static uint32_t s_big_alloc_count = 0;
        if (s_big_alloc_count < 10) {
            s_big_alloc_count++;
            const char *fname = (r2 && r2 < img->mem_size && img->mem[r2]) ? (const char*)G_PTR(r2) : "unknown";
            fprintf(stderr, "[MEM_BIG] malloc size=%u caller_lr=0x%08X (file=%s line=%u)%s\n",
                    r0, caller_lr, fname, r3, s_big_alloc_count == 10 ? " [further big alloc logs throttled]" : "");
        }
    }
    uint32_t ptr = guest_malloc(img, r0, caller_lr);
    g_acc_malloc_calls++;
    if (ptr) g_acc_malloc_bytes += r0;
    return ptr;
}

uint32_t wrap_calloc(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    uint32_t caller_lr = resolve_caller_lr(img, sp);
    uint32_t ptr = guest_calloc(img, r0, r1, caller_lr);
    g_acc_malloc_calls++;
    if (ptr) g_acc_malloc_bytes += (uint64_t)r0 * r1;
    return ptr;
}

uint32_t wrap_realloc(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    uint32_t caller_lr = resolve_caller_lr(img, sp);
    uint32_t ptr = guest_realloc(img, r0, r1, caller_lr);
    g_acc_malloc_calls++;
    if (ptr) g_acc_malloc_bytes += r1;
    return ptr;
}

uint32_t wrap_free(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    g_acc_free_calls++;
    guest_free(img, r0);
    return 0;
}

uint32_t wrap_memalign(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    uint32_t caller_lr = resolve_caller_lr(img, sp);
    uint32_t ptr = guest_memalign(img, r0, r1, caller_lr);
    g_acc_malloc_calls++;
    if (ptr) g_acc_malloc_bytes += r1;
    return ptr;
}

uint32_t wrap_dlmalloc_usable_size(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (r0 < 16) return 0;
    guest_block_t *blk = (guest_block_t*)G_PTR(r0 - 16);
    return (blk && blk->magic == HEAP_BLOCK_MAGIC) ? blk->size : 0;
}

/* POSIX memory and process operations */
uint32_t wrap_mmap(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    uint32_t len = r1;
    if (len == 0) return (uint32_t)-1;
    uint32_t addr = guest_malloc(img, len, g_guest_lr);
    return addr ? addr : (uint32_t)-1;
}

uint32_t wrap_munmap(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (r0) guest_free(img, r0);
    return 0;
}

uint32_t bridge_libc_get_heap_used_mb(void) {
    return (g_heap_cur - GUEST_HEAP_BASE) >> 20;
}

uint64_t bridge_libc_get_malloc_count(void) {
    return g_acc_malloc_calls;
}

uint64_t bridge_libc_get_free_count(void) {
    return g_acc_free_calls;
}
