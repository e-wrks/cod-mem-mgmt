#include "cod_region_storage.h"
#include "tlsf.h"

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#ifdef NDEBUG
#error "The model requires active assertions"
#endif

enum { PACKING, REPORTING, MANAGERS };
enum { BACKING_BYTES = 4096, ARRAY_ALIGNMENT = 16, FIELD_BYTES = 33 };
static const size_t no_slot = SIZE_MAX;

enum SlotState { SlotEmpty, SlotReserved, SlotReady, SlotTaken };

struct Descriptor {
    cod_region_extent supplied;
    cod_region_extent placed;
    size_t next;
    enum SlotState state;
};

struct Manager {
    cod_region_extent descriptors;
    size_t ready;
};

struct Roots {
    cod_region_extent manager[MANAGERS];
};

struct Offer {
    const cod_region_storage *owner;
    cod_region_extent supplied;
};

struct Layout {
    size_t bytes;
    size_t alignment;
};

struct ArrayHeader { size_t length; size_t capacity; };
struct OrdinaryRecord { uint64_t id; uint64_t samples[4]; };
struct LiveRecord { uint64_t id; uint64_t samples[5]; };

struct Box {
    uint64_t before;
    unsigned char field[FIELD_BYTES];
    uint64_t after;
};

static cod_region_extent reserve(cod_region_storage *owner, size_t size, size_t alignment)
{
    cod_region_extent extent = {0};
    assert(cod_region_storage_reserve(owner, 1, size, alignment, &extent) == COD_REGION_STORAGE_OK);
    return extent;
}

static cod_region_extent make_bytes(cod_region_storage *owner, size_t size,
                                    size_t alignment, unsigned char fill)
{
    cod_region_extent extent = reserve(owner, size, alignment);
    memset(cod_region_storage_address(owner, extent), fill, size);
    return extent;
}

static struct Manager *manager_at(cod_region_storage *owner, size_t root)
{
    assert(root < MANAGERS);
    struct Roots *roots = cod_region_storage_address(
        owner, (cod_region_extent){0, sizeof(struct Roots)});
    return cod_region_storage_address(owner, roots->manager[root]);
}

static void place_managers(cod_region_storage *owner)
{
    cod_region_extent roots_place = reserve(owner, sizeof(struct Roots), _Alignof(struct Roots));
    assert(roots_place.offset == 0);
    struct Roots *roots = cod_region_storage_address(owner, roots_place);
    for (size_t root = 0; root < MANAGERS; ++root) {
        const size_t slots = root == PACKING ? 3 : 2;
        roots->manager[root] = reserve(owner, sizeof(struct Manager), _Alignof(struct Manager));
        struct Manager *manager = manager_at(owner, root);
        *manager = (struct Manager){
            .descriptors = reserve(owner, slots * sizeof(struct Descriptor), _Alignof(struct Descriptor)),
            .ready = no_slot,
        };
        memset(cod_region_storage_address(owner, manager->descriptors), 0, manager->descriptors.size);
    }
}

/* The proof of origin accompanies an offer only at registration. The
   persistent descriptor can resolve its extent under the owning base. */
static size_t prepare_offer(cod_region_storage *owner, size_t root, struct Offer offer)
{
    if (offer.owner != owner || !offer.supplied.size ||
        !cod_region_storage_address(owner, offer.supplied))
        return no_slot;
    struct Manager *manager = manager_at(owner, root);
    struct Descriptor *descriptors = cod_region_storage_address(owner, manager->descriptors);
    const size_t count = manager->descriptors.size / sizeof(*descriptors);
    for (size_t slot = 0; slot < count; ++slot) {
        if (descriptors[slot].state == SlotEmpty) {
            descriptors[slot] = (struct Descriptor){
                .supplied = offer.supplied, .next = no_slot, .state = SlotReserved,
            };
            return slot;
        }
    }
    return no_slot;
}

static void cancel_offer(cod_region_storage *owner, size_t root, size_t slot)
{
    struct Manager *manager = manager_at(owner, root);
    struct Descriptor *descriptors = cod_region_storage_address(owner, manager->descriptors);
    assert(slot < manager->descriptors.size / sizeof(*descriptors));
    assert(descriptors[slot].state == SlotReserved);
    descriptors[slot] = (struct Descriptor){0};
}

static void publish_offer(cod_region_storage *owner, size_t root, size_t slot)
{
    struct Manager *manager = manager_at(owner, root);
    struct Descriptor *descriptors = cod_region_storage_address(owner, manager->descriptors);
    assert(slot < manager->descriptors.size / sizeof(*descriptors));
    assert(descriptors[slot].state == SlotReserved);
    descriptors[slot].next = manager->ready;
    descriptors[slot].state = SlotReady;
    manager->ready = slot;
}

static struct Layout array_layout(size_t capacity)
{
    if (capacity > (SIZE_MAX - sizeof(struct ArrayHeader)) / sizeof(uint64_t))
        return (struct Layout){0};
    return (struct Layout){
        sizeof(struct ArrayHeader) + capacity * sizeof(uint64_t), ARRAY_ALIGNMENT,
    };
}

static bool fit(cod_region_storage *owner, cod_region_extent supplied, struct Layout layout,
                cod_region_extent *place)
{
    if (!layout.bytes || !cod_region_storage_address(owner, supplied))
        return false;
    size_t start = supplied.offset;
    const size_t end = start + supplied.size;
    return cod_region_layout_reserve(&start, end, 1, layout.bytes, layout.alignment, place)
           == COD_REGION_STORAGE_OK;
}

static size_t take(cod_region_storage *owner, size_t root, struct Layout layout,
                   cod_region_extent *place)
{
    struct Manager *manager = manager_at(owner, root);
    struct Descriptor *descriptors = cod_region_storage_address(owner, manager->descriptors);
    for (size_t *link = &manager->ready; *link != no_slot;) {
        const size_t slot = *link;
        assert(slot < manager->descriptors.size / sizeof(*descriptors));
        struct Descriptor *record = &descriptors[slot];
        assert(record->state == SlotReady);
        if (fit(owner, record->supplied, layout, place)) {
            *link = record->next;
            record->next = no_slot;
            record->placed = *place;
            record->state = SlotTaken;
            return slot;
        }
        link = &record->next;
    }
    return no_slot;
}

static void return_placement(cod_region_storage *owner, size_t root, size_t slot)
{
    struct Manager *manager = manager_at(owner, root);
    struct Descriptor *descriptors = cod_region_storage_address(owner, manager->descriptors);
    assert(slot < manager->descriptors.size / sizeof(*descriptors));
    assert(descriptors[slot].state == SlotTaken);
    descriptors[slot].placed = (cod_region_extent){0};
    descriptors[slot].next = manager->ready;
    descriptors[slot].state = SlotReady;
    manager->ready = slot;
}

static cod_region_extent held_placement(cod_region_storage *owner, size_t root, size_t slot)
{
    struct Manager *manager = manager_at(owner, root);
    struct Descriptor *descriptors = cod_region_storage_address(owner, manager->descriptors);
    assert(slot < manager->descriptors.size / sizeof(*descriptors));
    assert(descriptors[slot].state == SlotTaken && descriptors[slot].next == no_slot);
    return descriptors[slot].placed;
}

static void expect_chain(cod_region_storage *owner, size_t root, const size_t *expected, size_t count)
{
    struct Manager *manager = manager_at(owner, root);
    struct Descriptor *descriptors = cod_region_storage_address(owner, manager->descriptors);
    size_t next = manager->ready;
    for (size_t i = 0; i < count; ++i) {
        assert(next == expected[i] && next < manager->descriptors.size / sizeof(*descriptors));
        assert(descriptors[next].state == SlotReady);
        assert(cod_region_storage_address(owner, descriptors[next].supplied) != NULL);
        assert(descriptors[next].placed.size == 0);
        next = descriptors[next].next;
    }
    assert(next == no_slot);
}

static size_t offer_extent(cod_region_storage *owner, size_t root, cod_region_extent extent)
{
    const size_t slot = prepare_offer(owner, root, (struct Offer){owner, extent});
    assert(slot != no_slot);
    publish_offer(owner, root, slot);
    return slot;
}

static void expect_fill(cod_region_storage *owner, cod_region_extent extent, unsigned char value)
{
    const unsigned char *bytes = cod_region_storage_address(owner, extent);
    assert(bytes != NULL);
    for (size_t i = 0; i < extent.size; ++i)
        assert(bytes[i] == value);
}

static void expect_neighbors(cod_region_storage *owner, cod_region_extent box)
{
    const struct Box *object = cod_region_storage_address(owner, box);
    assert(object->before == UINT64_C(0x1122334455667788));
    assert(object->after == UINT64_C(0x9988776655443322));
}

static void initialize_array(cod_region_storage *owner, cod_region_extent place, uint64_t element)
{
    unsigned char *bytes = cod_region_storage_address(owner, place);
    const struct ArrayHeader header = {.length = 1, .capacity = 1};
    assert((uintptr_t)bytes % ARRAY_ALIGNMENT == 0);
    assert(place.size == sizeof(header) + sizeof(element));
    memcpy(bytes, &header, sizeof(header));
    memcpy(bytes + sizeof(header), &element, sizeof(element));
}

static void expect_array(cod_region_storage *owner, cod_region_extent place, uint64_t expected)
{
    const unsigned char *bytes = cod_region_storage_address(owner, place);
    struct ArrayHeader header;
    uint64_t element;
    assert((uintptr_t)bytes % ARRAY_ALIGNMENT == 0);
    memcpy(&header, bytes, sizeof(header));
    memcpy(&element, bytes + sizeof(header), sizeof(element));
    assert(header.length == 1 && header.capacity == 1 && element == expected);
}

int main(void)
{
    assert(_Alignof(max_align_t) >= ARRAY_ALIGNMENT);
    assert(sizeof(struct ArrayHeader) == 16 && offsetof(struct Box, field) == 8);
    assert(sizeof(struct OrdinaryRecord) == 40 && sizeof(struct LiveRecord) == 48);
    cod_region_storage source = {0};
    assert(cod_region_storage_open(&source, BACKING_BYTES) == COD_REGION_STORAGE_OK);
    assert((uintptr_t)source.bytes % ARRAY_ALIGNMENT == 0);
    place_managers(&source);

    const struct OrdinaryRecord original = {.id = 31, .samples = {3, 1, 4, 1}};
    cod_region_extent ordinary = reserve(&source, sizeof(original), _Alignof(struct OrdinaryRecord));
    memcpy(cod_region_storage_address(&source, ordinary), &original, sizeof(original));
    cod_region_extent extra = make_bytes(&source, 24, 8, 0x32);
    const struct LiveRecord preserved = {.id = 73, .samples = {2, 7, 1, 8, 2}};
    cod_region_extent live = reserve(&source, sizeof(preserved), ARRAY_ALIGNMENT);
    memcpy(cod_region_storage_address(&source, live), &preserved, sizeof(preserved));
    cod_region_extent reporting_first = make_bytes(&source, 48, 16, 0x34);
    cod_region_extent reporting_second = make_bytes(&source, 64, 16, 0x35);
    cod_region_extent box = reserve(&source, sizeof(struct Box), ARRAY_ALIGNMENT);
    {
        struct Box *object = cod_region_storage_address(&source, box);
        object->before = UINT64_C(0x1122334455667788);
        object->after = UINT64_C(0x9988776655443322);
        memset(object->field, 0xc3, sizeof(object->field));
    }
    const cod_region_extent field = {box.offset + offsetof(struct Box, field), FIELD_BYTES};

    const size_t min_pool = tlsf_pool_overhead() + tlsf_block_size_min();
    assert(field.size < min_pool && field.offset % tlsf_align_size() == 0);
    cod_region_extent place = {7, 11};
    assert(!fit(&source, field, array_layout(2), &place));
    assert(!fit(&source, field, array_layout(SIZE_MAX), &place));
    assert(place.offset == 7 && place.size == 11);
    assert(fit(&source, field, array_layout(1), &place));
    assert(place.offset - field.offset == 8);
    assert(field.offset + field.size - (place.offset + place.size) == 1);
    expect_fill(&source, field, 0xc3);
    expect_neighbors(&source, box);

    const cod_region_storage unrelated = {.bytes = source.bytes, .used = source.used, .capacity = source.capacity};
    assert(prepare_offer(&source, PACKING, (struct Offer){&unrelated, ordinary}) == no_slot);
    const size_t ordinary_slot = prepare_offer(&source, PACKING, (struct Offer){&source, ordinary});
    assert(ordinary_slot != no_slot);
    assert(take(&source, PACKING, (struct Layout){40, 8}, &place) == no_slot);
    assert(memcmp(cod_region_storage_address(&source, ordinary), &original, sizeof(original)) == 0);
    publish_offer(&source, PACKING, ordinary_slot);
    const size_t extra_slot = offer_extent(&source, PACKING, extra);
    const size_t cancelled = prepare_offer(&source, PACKING, (struct Offer){&source, field});
    assert(cancelled != no_slot);
    cancel_offer(&source, PACKING, cancelled);
    expect_fill(&source, field, 0xc3);
    expect_neighbors(&source, box);
    const size_t field_slot = offer_extent(&source, PACKING, field);
    assert(field_slot == cancelled);

    const size_t reporting_old = offer_extent(&source, REPORTING, reporting_first);
    const size_t reporting_new = offer_extent(&source, REPORTING, reporting_second);
    const size_t reporting_chain[] = {reporting_new, reporting_old};
    expect_chain(&source, REPORTING, reporting_chain, 2);
    assert(take(&source, PACKING, array_layout(1), &place) == field_slot);
    initialize_array(&source, place, 42);
    expect_array(&source, place, 42);
    expect_neighbors(&source, box);
    const size_t packing_chain[] = {extra_slot, ordinary_slot};
    expect_chain(&source, PACKING, packing_chain, 2);

    const size_t source_used = source.used;
    assert(source.capacity - source.used >= live.size);
    assert(prepare_offer(&source, PACKING, (struct Offer){&source, live}) == no_slot);
    assert(source.used == source_used);
    assert(take(&source, PACKING, (struct Layout){48, 16}, &place) == no_slot);
    assert(memcmp(cod_region_storage_address(&source, live), &preserved, sizeof(preserved)) == 0);
    expect_chain(&source, PACKING, packing_chain, 2);
    expect_chain(&source, REPORTING, reporting_chain, 2);

    cod_region_storage moved = {0};
    assert(cod_region_storage_open_layout(&moved, source.capacity) == COD_REGION_STORAGE_OK);
    assert(moved.bytes != source.bytes && (uintptr_t)moved.bytes % ARRAY_ALIGNMENT == 0);
    memcpy(moved.bytes, source.bytes, source.used);
    moved.used = source.used;
    cod_region_storage_release(&source);
    assert(!source.bytes);

    expect_chain(&moved, PACKING, packing_chain, 2);
    expect_chain(&moved, REPORTING, reporting_chain, 2);
    expect_array(&moved, held_placement(&moved, PACKING, field_slot), 42);
    expect_neighbors(&moved, box);
    assert(memcmp(cod_region_storage_address(&moved, live), &preserved, sizeof(preserved)) == 0);
    const size_t picked = take(&moved, REPORTING, (struct Layout){56, 16}, &place);
    assert(picked == reporting_new && place.offset == reporting_second.offset);
    memset(cod_region_storage_address(&moved, place), 0x51, place.size);
    expect_fill(&moved, place, 0x51);
    return_placement(&moved, REPORTING, picked);
    expect_chain(&moved, REPORTING, reporting_chain, 2);

    assert(take(&moved, PACKING, (struct Layout){40, 8}, &place) == ordinary_slot);
    assert(place.offset == ordinary.offset && place.size == ordinary.size);
    memset(cod_region_storage_address(&moved, place), 0x60, place.size);
    expect_fill(&moved, place, 0x60);
    return_placement(&moved, PACKING, ordinary_slot);
    return_placement(&moved, PACKING, field_slot);
    assert(take(&moved, PACKING, array_layout(1), &place) == field_slot);
    assert(place.offset == field.offset + 8);
    initialize_array(&moved, place, 83);
    expect_array(&moved, place, 83);
    expect_neighbors(&moved, box);
    assert(memcmp(cod_region_storage_address(&moved, live), &preserved, sizeof(preserved)) == 0);
    return_placement(&moved, PACKING, field_slot);
    const size_t final_packing[] = {field_slot, ordinary_slot, extra_slot};
    expect_chain(&moved, PACKING, final_packing, 3);
    expect_chain(&moved, REPORTING, reporting_chain, 2);
    cod_region_storage_release(&moved);

    printf("PASS: 33-byte field, 8-byte padding, 24-byte array, 1-byte slack, TLSF pool minimum %zu\n",
           min_pool);
    printf("PASS: %zu-byte descriptors, %zu-byte managers, two roots, same-owner metadata and refusal\n",
           sizeof(struct Descriptor), sizeof(struct Manager));
    puts("PASS: both ready chains, sentinels, live array and neighbors survive relocation");
}
