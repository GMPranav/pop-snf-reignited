/* The segregated free-list guest allocator: alignment, reuse, coalescing, realloc, memalign and exhaustion. */
#include "bridge/libc_internal.h"
#include "test_util.h"

#include <string.h>
#include <vector>

int main(void) {
    elf32_image_t *img = elf32_image_create(128u * 1024 * 1024); /* 64 MB of heap above GUEST_HEAP_BASE */
    CHECK(img != nullptr);
    if (!img) return test_result();
    bridge_libc_init_heap(img);

    /* Alignment and separation */
    uint32_t a = guest_malloc(img, 100, 1);
    uint32_t b = guest_malloc(img, 100, 1);
    uint32_t c = guest_malloc(img, 100, 1);
    CHECK(a >= GUEST_HEAP_BASE && (a & 15) == 0);
    CHECK((b & 15) == 0 && (c & 15) == 0);
    CHECK(b >= a + 100 && c >= b + 100);
    CHECK(guest_malloc(img, 0, 1) != 0);

    /* Freed neighbours merge and are reused by a larger request */
    guest_free(img, a);
    guest_free(img, b);
    uint32_t big = guest_malloc(img, 200, 1);
    CHECK(big == a);
    guest_free(img, big);

    /* Double and bogus frees are ignored */
    CHECK(guest_free(img, big) == 0);
    CHECK(guest_free(img, 0x1234) == 0);
    CHECK(guest_free(img, 0) == 0);

    /* realloc keeps the contents, whether it grows in place or moves */
    uint32_t r = guest_malloc(img, 64, 1);
    uint32_t blocker = guest_malloc(img, 64, 1);
    memset(img->mem + r, 0x5A, 64);
    uint32_t grown = guest_realloc(img, r, 4096, 1);
    CHECK(grown != 0 && grown != r);
    CHECK(img->mem[grown] == 0x5A && img->mem[grown + 63] == 0x5A);
    CHECK(guest_realloc(img, grown, 16, 1) == grown); /* shrinking stays */
    CHECK(guest_realloc(img, grown, 0, 1) == 0);      /* frees */
    guest_free(img, blocker);

    /* calloc clears recycled memory and rejects overflow */
    uint32_t dirty = guest_malloc(img, 256, 1);
    memset(img->mem + dirty, 0xFF, 256);
    guest_free(img, dirty);
    uint32_t clean = guest_calloc(img, 16, 16, 1);
    bool all_zero = true;
    for (int i = 0; i < 256; ++i) all_zero = all_zero && img->mem[clean + i] == 0;
    CHECK(all_zero);
    CHECK(guest_calloc(img, 0x10000, 0x10001, 1) == 0);

    /* memalign */
    for (uint32_t alignment : { 32u, 64u, 1024u, 4096u }) {
        uint32_t p = guest_memalign(img, alignment, 300, 1);
        CHECK(p != 0 && (p & (alignment - 1)) == 0);
        memset(img->mem + p, 1, 300);
        CHECK(guest_free(img, p) >= 300);
    }

    /* A churn of mixed sizes never hands out overlapping blocks */
    struct Block { uint32_t addr, size; uint8_t tag; };
    std::vector<Block> live;
    uint32_t seed = 12345;
    bool intact = true;
    for (int step = 0; step < 20000; ++step) {
        seed = seed * 1103515245u + 12345u;
        if (live.size() < 200 && (seed & 3) != 0) {
            Block block = { 0, (seed >> 8) % 2000 + 1, (uint8_t)step };
            block.addr = guest_malloc(img, block.size, 1);
            if (!block.addr) { intact = false; break; }
            memset(img->mem + block.addr, block.tag, block.size);
            live.push_back(block);
        } else if (!live.empty()) {
            size_t index = (seed >> 4) % live.size();
            const Block &block = live[index];
            for (uint32_t i = 0; i < block.size; ++i) intact = intact && img->mem[block.addr + i] == block.tag;
            guest_free(img, block.addr);
            live.erase(live.begin() + index);
        }
    }
    CHECK(intact);

    /* Exhaustion returns 0 */
    CHECK(guest_malloc(img, 200u * 1024 * 1024, 1) == 0);

    /* Re-initializing gives an empty heap again */
    bridge_libc_init_heap(img);
    CHECK(guest_malloc(img, 16, 1) == GUEST_HEAP_BASE + 16);
    CHECK(bridge_libc_get_heap_used_mb() == 0);

    elf32_image_destroy(img);
    return test_result();
}
