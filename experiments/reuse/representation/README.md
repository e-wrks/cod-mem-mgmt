# Reuse stage 2 native representation model

The GCC optimized and ASan/UBSan executions passed on x86-64 Linux. This model uses the existing native region layout and address helpers on a 4 KiB owner image. The image holds root locators, two managers, their descriptor storage and the supplied payloads. The two managers hold links and extents relative to the image. Only the live controller retains the backing address. The model rebuilds it after relocation. [Manager placement](https://github.com/e-wrks/cod-lang/blob/v0.8.0/design/ReuseImplementationPlan.md#required-manager-shape) · [Native region helpers](https://github.com/e-wrks/cod-seed/blob/a11b07f1c5dc340d33bdd56b2e7dfdded577753e/booter/shared/include/cod_region_storage.h)

## External offers and bounded construction

- The model supplies a separately constructed 40-byte record and a selected 33-byte field. Reserving a descriptor leaves the offer unavailable and preserves the original data. Canceling a reservation preserves the field and makes the metadata slot available. Publishing the reserved offer adds it to the ready list without allocation or a payload write. A foreign owner control with the same backing address is rejected at registration.
- The field begins eight bytes before the next 16-byte boundary. An array with a 16-byte header and one 8-byte element fits after the alignment padding and leaves one byte of slack. The model holds the whole supplied extent while the placement is live, including that slack. Capacity two and arithmetic-overflow requests leave the fit output, the original field contents and the adjacent initialized fields intact.
- The selected field is eight-byte aligned and smaller than pinned TLSF's 40-byte minimum whole pool. The model obtains TLSF's minimum block and pool overhead through its public queries. The selected field can satisfy the array request through an external descriptor. The whole-pool alternative would need a different, exclusively supplied extent. [Pinned TLSF header](https://github.com/mattconte/tlsf/blob/deff9ab509341f264addbd3c8ada533678591905/tlsf.h#L70-L76)
- All three slots in one manager are reserved by live or ready entries when it refuses a new 48-byte record. The owner still has fresh capacity. The old record's values and both ready lists remain intact, and the exhausted manager cannot issue a 48-byte replacement. The new array's header and element are written before use. Subsequent checks use the initialized placement and the adjacent fields that retain their original storage.

## Relocation and metadata

The destination allocation is distinct and satisfies the same 16-byte alignment bound. The model copies the used prefix, releases the source and reacquires both managers from the relocated roots. Two-entry ready chains and the end sentinel of each list survive. An in-use array still contains 42, the original neighbors and refused record keep their values, and each manager can take and return a placement. The selected field is issued again at the same owner-relative offset and initialized with 83.

| Persistent state | LP64 bytes in this model |
| --- | --- |
| Two root locators | 32 |
| Two manager records, with descriptor extent and ready head | 48 |
| Five descriptors, with supplied and active placement bounds, next slot index and state | 240 |

Registration requires one descriptor per owned offer, including those currently in use. This model exhausts fixed descriptor storage intentionally. A descriptor costs 48 bytes on this host, which exceeds the 33-byte offer in the field case. This cost is part of the representation choice for a practical workload. Descriptor growth, coalescing and allocation tuning are separate decisions. Ready-list selection is a bounded linear scan, used here to demonstrate the representation and fit protocol.

## Source delivery boundary

The model uses TLSF's alignment, minimum-block and pool-overhead queries. It implements its own descriptor lists. The native helper checks a subrange against the used prefix of the backing. A CoD caller must also establish the selected field's owner, access, bounds, layout and permission to initialize there. [Bounded fit](https://github.com/e-wrks/cod-lang/blob/v0.8.0/design/RegionalOwnership.md#fitting-and-reusing-storage) · [Construction in reused storage](https://github.com/e-wrks/cod-lang/blob/v0.8.0/design/ConstructionAndAcquisition.md#initialization-in-reused-storage)

The byte counts above describe native LP64 records, including the model's `size_t` offsets. CoD's [stored graph links](https://github.com/e-wrks/cod-lang/blob/v0.8.0/spec/Regions.md#graph-edges-and-backing-movement) have the width selected by their own graph. The [mixed-width comparison](../../../papers/CoarseGrainedOwnership.md#mixing-32-bit-and-64-bit-links-in-one-program) shows how this choice affects record size. Two managers in the image still move together. The model establishes no result about independent growth or cleanup of native resource collections.

## Reproduction

Original CoD revision `500c78765e3db06b86af28e3e1b73d01e6984a29`. Upstream TLSF `deff9ab509341f264addbd3c8ada533678591905`. Linux 6.12.118+deb13-amd64 x86-64 and GCC 14.2.0 (Debian 14.2.0-19).

For a public replay, set `COD_INCLUDE` to the absolute path of `booter/shared/include` in [cod-seed at a11b07f](https://github.com/e-wrks/cod-seed/blob/a11b07f1c5dc340d33bdd56b2e7dfdded577753e/booter/shared/include/cod_region_storage.h). The optimized build reproduced the transcript below with this header and GCC 14.2.0 on x86-64 Linux. The original results below keep their own build provenance. Run the commands from the root of this repository.

```sh
set -eu
: "${COD_INCLUDE:?Set COD_INCLUDE to the directory containing cod_region_storage.h}"
reuse_run=$(mktemp -d "${TMPDIR:-/tmp}/cod-reuse-model.XXXXXX")
cp experiments/reuse/representation/native_reuse_model.c "$reuse_run/"
cd "$reuse_run"
git clone https://github.com/mattconte/tlsf.git upstream
git -C upstream checkout --detach deff9ab509341f264addbd3c8ada533678591905
git -C upstream rev-parse HEAD
mkdir -p output
cc -std=c11 -O2 -Werror -Wall -Wextra -I "$COD_INCLUDE" -I upstream \
  -c native_reuse_model.c -o output/model.o
cc -std=c11 -O2 -I upstream -c upstream/tlsf.c -o output/tlsf.o
cc output/model.o output/tlsf.o -o output/model
./output/model
cc -std=c11 -O0 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
  -fno-pie -no-pie -I "$COD_INCLUDE" -I upstream \
  native_reuse_model.c upstream/tlsf.c -o output/model.san
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 ./output/model.san
sha256sum native_reuse_model.c upstream/tlsf.c upstream/tlsf.h
```

Both exits were 0. The sanitizer run emitted no diagnostics.

```text
PASS: 33-byte field, 8-byte padding, 24-byte array, 1-byte slack, TLSF pool minimum 40
PASS: 48-byte descriptors, 24-byte managers, two roots, same-owner metadata and refusal
PASS: both ready chains, sentinels, live array and neighbors survive relocation
```

```text
e88f9010da7546e8409b48019436306007f0408d1c4aae7d6ff405d303ebf14b  native_reuse_model.c
2a0f8cfc9cfe6114ccdc6cf22339059440b16f1149b5107bead4ae4c3a0d50e2  upstream/tlsf.c
f7f73c48810ba60203095667c226e5a600a6ea0f69afba48efff6efbaa628d4f  upstream/tlsf.h
```
