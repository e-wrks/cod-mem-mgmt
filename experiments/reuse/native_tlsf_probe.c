#include "tlsf.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef NDEBUG
#error "The probe requires active assertions"
#endif

#ifdef REUSE_ASAN_GAPS
#include <sanitizer/asan_interface.h>
#endif

enum {
    ARENA_ALIGN = 128,
    ARENA_BYTES = 32768,
    GAP_BYTE = 0xa5,
    SLOT_BYTES = 32,
    SLOT_COUNT = 3,
    A_BLOCK = 288,
    B_BLOCK = 1024,
    EXTRA_BLOCK = 768,
};

enum Placement { A_CONTROL, A_POOL, SLOTS, B_CONTROL, B_POOL, A_EXTRA, PLACEMENTS };

struct Span {
    unsigned char *start;
    size_t size;
};

struct FixedSlots {
    unsigned used;
    _Alignas(SLOT_BYTES) unsigned char data[SLOT_COUNT][SLOT_BYTES];
};

struct Walk {
    struct Span pool;
    size_t used_count;
    size_t used_bytes;
    size_t free_count;
    size_t free_bytes;
};

static size_t backing_allocations;
static size_t backing_returns;

void *__real_aligned_alloc(size_t alignment, size_t bytes);
void __real_free(void *pointer);

void *__wrap_aligned_alloc(size_t alignment, size_t bytes)
{
    assert(++backing_allocations == 1);
    return __real_aligned_alloc(alignment, bytes);
}

void __wrap_free(void *pointer)
{
    assert(backing_allocations == 1 && ++backing_returns == 1);
    __real_free(pointer);
}

void *__wrap_malloc(size_t bytes) { (void)bytes; abort(); }
void *__wrap_calloc(size_t count, size_t size) { (void)count; (void)size; abort(); }
void *__wrap_realloc(void *pointer, size_t size) { (void)pointer; (void)size; abort(); }

static unsigned char *slot_take(struct FixedSlots *manager)
{
    for (unsigned i = 0; i < SLOT_COUNT; ++i) {
        const unsigned bit = 1U << i;
        if (!(manager->used & bit)) {
            manager->used |= bit;
            return manager->data[i];
        }
    }
    return NULL;
}

static void slot_return(struct FixedSlots *manager, unsigned char *slot)
{
    for (unsigned i = 0; i < SLOT_COUNT; ++i) {
        if (slot == manager->data[i]) {
            const unsigned bit = 1U << i;
            assert(manager->used & bit);
            manager->used &= ~bit;
            return;
        }
    }
    abort();
}

static void expect_bytes(const unsigned char *start, size_t size, unsigned char expected)
{
    for (size_t i = 0; i < size; ++i)
        assert(start[i] == expected);
}

static void guard_gaps(unsigned char *arena, const struct Span spans[], int after)
{
    unsigned char *gap = arena;
    for (size_t i = 0; i <= PLACEMENTS; ++i) {
        unsigned char *end = i == PLACEMENTS ? arena + ARENA_BYTES : spans[i].start;
        const size_t size = (size_t)(end - gap);
#ifdef REUSE_ASAN_GAPS
        if (after)
            __asan_unpoison_memory_region(gap, size);
        else
            __asan_poison_memory_region(gap, size);
#endif
        if (after)
            expect_bytes(gap, size, GAP_BYTE);
        if (i < PLACEMENTS)
            gap = end + spans[i].size;
    }
}

static void expect_inside(struct Span span, const void *pointer, size_t size)
{
    const uintptr_t address = (uintptr_t)pointer;
    const uintptr_t start = (uintptr_t)span.start;
    assert(address >= start && address - start <= span.size);
    assert(size <= span.size - (address - start));
}

static void observe_block(void *pointer, size_t size, int used, void *state)
{
    struct Walk *walk = state;
    expect_inside(walk->pool, pointer, size);
    assert((uintptr_t)pointer % tlsf_align_size() == 0);
    if (used) {
        ++walk->used_count;
        walk->used_bytes += size;
    } else {
        ++walk->free_count;
        walk->free_bytes += size;
    }
}

static void expect_pool(struct Span pool, size_t used_count, size_t used_bytes,
                        size_t free_count, size_t free_bytes)
{
    struct Walk walk = {.pool = pool};
    tlsf_walk_pool(pool.start, observe_block, &walk);
    assert(tlsf_check_pool(pool.start) == 0);
    assert(walk.used_count == used_count && walk.used_bytes == used_bytes);
    assert(walk.free_count == free_count && walk.free_bytes == free_bytes);
}

int main(void)
{
    /* Exact split and class-boundary expectations for the pinned LP64 build. */
    assert(sizeof(void *) == 8 && sizeof(size_t) == 8);
    assert(tlsf_align_size() == 8 && tlsf_block_size_min() == 24);
    assert(tlsf_alloc_overhead() == 8 && tlsf_pool_overhead() == 16);
    const size_t sizes[PLACEMENTS] = {
        [A_CONTROL] = tlsf_size(),
        [A_POOL] = A_BLOCK + tlsf_pool_overhead(),
        [SLOTS] = sizeof(struct FixedSlots),
        [B_CONTROL] = tlsf_size(),
        [B_POOL] = B_BLOCK + tlsf_pool_overhead(),
        [A_EXTRA] = EXTRA_BLOCK + tlsf_pool_overhead(),
    };

    unsigned char *arena = aligned_alloc(ARENA_ALIGN, ARENA_BYTES);
    assert(arena != NULL);
    memset(arena, GAP_BYTE, ARENA_BYTES);
    struct Span spans[PLACEMENTS];
    size_t end = 0;
    for (size_t i = 0; i < PLACEMENTS; ++i) {
        const size_t start = (end / ARENA_ALIGN + 1) * ARENA_ALIGN;
        assert(start < ARENA_BYTES && sizes[i] <= ARENA_BYTES - start);
        spans[i] = (struct Span){arena + start, sizes[i]};
        end = start + sizes[i];
    }
    guard_gaps(arena, spans, 0);

    tlsf_t a = tlsf_create(spans[A_CONTROL].start);
    tlsf_t b = tlsf_create(spans[B_CONTROL].start);
    assert(a == spans[A_CONTROL].start && b == spans[B_CONTROL].start && a != b);
    assert(tlsf_add_pool(a, spans[A_POOL].start, sizes[A_POOL]) == spans[A_POOL].start);
    assert(tlsf_add_pool(b, spans[B_POOL].start, sizes[B_POOL]) == spans[B_POOL].start);
    struct FixedSlots *slots = (void *)spans[SLOTS].start;
    slots->used = 0;

    unsigned char *slot0 = slot_take(slots);
    assert(slot0 == slots->data[0] && (uintptr_t)slot0 % SLOT_BYTES == 0);
    memset(slot0, 0x10, SLOT_BYTES);
    unsigned char *below = tlsf_malloc(a, 248);
    assert(below && tlsf_block_size(below) == 248);
    expect_inside(spans[A_POOL], below, 248);
    expect_pool(spans[A_POOL], 1, 248, 1, 32);

    unsigned char *aligned = tlsf_memalign(b, 128, 73);
    expect_inside(spans[B_POOL], aligned, 73);
    assert((uintptr_t)aligned % 128 == 0 && tlsf_block_size(aligned) == 80);
    memset(aligned, 0x42, 73);
    tlsf_free(a, below);
    expect_pool(spans[A_POOL], 0, 0, 1, A_BLOCK);

    unsigned char *boundary = tlsf_malloc(a, 256);
    assert(boundary == below && tlsf_block_size(boundary) == 256);
    expect_pool(spans[A_POOL], 1, 256, 1, 24);
    memset(boundary, 0x5a, 256);
    unsigned char *remainder = tlsf_malloc(a, 24);
    expect_inside(spans[A_POOL], remainder, 24);
    assert(remainder == boundary + 256 + tlsf_alloc_overhead());
    memset(remainder, 0x36, 24);
    assert(tlsf_malloc(a, 24) == NULL);
    expect_pool(spans[A_POOL], 2, A_BLOCK - tlsf_alloc_overhead(), 0, 0);

    unsigned char *other = tlsf_malloc(b, 56);
    expect_inside(spans[B_POOL], other, 56);
    assert(other + 56 <= aligned || aligned + 73 <= other);
    memset(other, 0x24, 56);
    unsigned char *slot1 = slot_take(slots);
    unsigned char *slot2 = slot_take(slots);
    assert(slot1 == slots->data[1] && slot2 == slots->data[2]);
    memset(slot1, 0x11, SLOT_BYTES);
    memset(slot2, 0x12, SLOT_BYTES);
    assert(slot_take(slots) == NULL);
    expect_bytes(aligned, 73, 0x42);
    expect_bytes(slot0, SLOT_BYTES, 0x10);
    expect_bytes(boundary, 256, 0x5a);
    expect_bytes(remainder, 24, 0x36);

    tlsf_free(a, remainder);
    unsigned char *reused = tlsf_malloc(a, 24);
    assert(reused == remainder);
    expect_bytes(boundary, 256, 0x5a);
    slot_return(slots, slot1);
    assert(slot_take(slots) == slot1);
    memset(slot1, 0x61, SLOT_BYTES);
    tlsf_free(a, boundary);
    tlsf_free(a, reused);
    expect_pool(spans[A_POOL], 0, 0, 1, A_BLOCK);

    unsigned char *unsplit = tlsf_malloc(a, 264);
    assert(unsplit == boundary && tlsf_block_size(unsplit) == A_BLOCK);
    memset(unsplit, 0x17, 264);
    expect_pool(spans[A_POOL], 1, A_BLOCK, 0, 0);
    assert(tlsf_malloc(a, 24) == NULL);

    expect_bytes(spans[A_EXTRA].start, sizes[A_EXTRA], GAP_BYTE);
    assert(tlsf_add_pool(a, spans[A_EXTRA].start, sizes[A_EXTRA]) == spans[A_EXTRA].start);
    unsigned char *new_block = tlsf_malloc(a, 64);
    expect_inside(spans[A_EXTRA], new_block, 64);
    memset(new_block, 0x79, 64);
    expect_pool(spans[A_EXTRA], 1, 64, 1, EXTRA_BLOCK - 64 - tlsf_alloc_overhead());
    assert(tlsf_check(a) == 0 && tlsf_check(b) == 0);
    assert(tlsf_check_pool(spans[B_POOL].start) == 0);
    expect_bytes(aligned, 73, 0x42);
    expect_bytes(other, 56, 0x24);
    expect_bytes(unsplit, 264, 0x17);
    expect_bytes(new_block, 64, 0x79);
    expect_bytes(slot0, SLOT_BYTES, 0x10);
    expect_bytes(slot1, SLOT_BYTES, 0x61);
    expect_bytes(slot2, SLOT_BYTES, 0x12);

    tlsf_free(b, other);
    tlsf_free(a, new_block);
    expect_pool(spans[A_EXTRA], 0, 0, 1, EXTRA_BLOCK);
    tlsf_remove_pool(a, spans[A_EXTRA].start);
    assert(tlsf_malloc(a, 24) == NULL);
    slot_return(slots, slot2);
    tlsf_free(b, aligned);
    tlsf_free(a, unsplit);
    slot_return(slots, slot0);
    slot_return(slots, slot1);
    assert(slots->used == 0);
    expect_pool(spans[A_POOL], 0, 0, 1, A_BLOCK);
    expect_pool(spans[B_POOL], 0, 0, 1, B_BLOCK);
    assert(tlsf_check(a) == 0 && tlsf_check(b) == 0);
    tlsf_remove_pool(a, spans[A_POOL].start);
    tlsf_remove_pool(b, spans[B_POOL].start);
    assert(tlsf_check(a) == 0 && tlsf_check(b) == 0);
    tlsf_destroy(a);
    tlsf_destroy(b);
    guard_gaps(arena, spans, 1);
    free(arena);
    assert(backing_allocations == 1 && backing_returns == 1);

    printf("PASS: arena=%d control=%zu fixed=%zu pools=%zu/%zu/%zu alignment=%d\n",
           ARENA_BYTES, tlsf_size(), sizeof(struct FixedSlots),
           sizes[A_POOL], sizes[B_POOL], sizes[A_EXTRA], ARENA_ALIGN);
    puts("PASS: independent controls, 248/256 class boundary, 24-byte split,");
    puts("      264-byte unsplit request, alignment, isolated exhaustion,");
    puts("      same-address reuse, later pool registration/removal and guard gaps");
    puts("PASS: one caller backing allocation and one return");
}
