# Reuse stage 1 native extraction result

Both linked C builds passed on x86-64 Linux. One 32,768-byte, 128-aligned caller allocation held two TLSF controls with independent pool lists and one three-slot manager. The initial placement also reserved a disjoint extent for replenishment. The experiment registered that extent with A after A exhausted its original pool. [Manager shape](https://github.com/e-wrks/cod-lang/blob/v0.8.0/design/ReuseImplementationPlan.md#required-manager-shape)

**Scope.** The managers can exhaust their own pools independently while sharing a single backing and its release point. CoD's [placement rule](https://github.com/e-wrks/cod-lang/blob/v0.8.0/spec/BuiltinModules.md#manager-selection-and-field-policy) keeps an allocating collection with its selected manager through growth and eligible retirement. The [second experiment](representation/README.md) studies relocation inside one owner. The [production resource collection plan](https://github.com/e-wrks/cod-lang/blob/930e1916d3daab008321770857a357c8f0985de6/design/ProductionWidgetOwnership.md#independent-backing-for-each-collection) gives each independent construction a separate backing lifetime. Neither C experiment implements that plan.

## Inputs and observations

- When A serviced 248 bytes just below the 256-byte size-class threshold, its 288-byte free block split into a 248-byte used block and a 32-byte free block. After return and coalescing, the 256-byte request produced a 24-byte free block, the exact minimum. A second allocation consumed that remainder. The next 24-byte request failed, returning the remainder made a new request return the same address, and the 256-byte payload remained intact. Upstream puts the adjusted requests for 248 and 256 into search classes (0,31) and (1,0), respectively. [Size-class mapping](https://github.com/mattconte/tlsf/blob/deff9ab509341f264addbd3c8ada533678591905/tlsf.c#L513-L541)
- The 264-byte request left 24 bytes before accounting for an additional header. TLSF handed out the full 288-byte block, and a pool walk found no separate free block. [Split condition](https://github.com/mattconte/tlsf/blob/deff9ab509341f264addbd3c8ada533678591905/tlsf.c#L641-L665)
- B returned a 128-aligned block for 73 bytes and then satisfied a separate 56-byte request while A was exhausted. Both B payload patterns survived A's subsequent reuse, splitting and replenishment. The fixed-slot manager filled all three 32-byte slots, failed its fourth request, then reissued the exact returned slot while the other two patterns survived.
- A's replenishment issued a 64-byte block inside the newly registered extent while its prior payload stayed live. Returning the new block coalesced the extra pool. Removing that pool restored A's exhausted state while the original allocation was still live. Final returns coalesced both initial pools before removal and passed both control checks.
- The layout used two 6,536-byte controls, a 128-byte fixed-slot object and 304-, 1,040- and 784-byte pools for A, B and A's replenishment, respectively. Assertions checked placement and the extents reported by pool walks. Guard gaps between every placement stayed intact. ASan additionally poisoned those gaps to detect reads or writes crossing the supplied spans.

## Persistent allocation inventory

| State | Placement and update |
| --- | --- |
| TLSF control | Each supplied control span holds an embedded list sentinel, one first-level bitmap, 25 second-level bitmaps and a 25-by-32 free-list head table on this host. Creation initializes the lists to the instance's own sentinel. Insert/remove mutate existing links, heads and bitmaps. [Control structure and free-list operations](https://github.com/mattconte/tlsf/blob/deff9ab509341f264addbd3c8ada533678591905/tlsf.c#L345-L354) · [Control construction](https://github.com/mattconte/tlsf/blob/deff9ab509341f264addbd3c8ada533678591905/tlsf.c#L797-L813) |
| Pool and block state | Each pool supplies size/flag words, in-band free-list links, a backward physical link when the predecessor is free and a terminal zero-size sentinel. The first block's conceptual predecessor field is before the supplied pool and its previous-used flag prevents reads of that field. Next-block predecessor pointers occupy bytes at the end of the previous free block. Splits and coalescing write existing pool storage. Extra pools enter the same instance's free lists. There is no separately allocated pool-directory record. The probe retains pool handles in its local array for checking and removal. [Block layout](https://github.com/mattconte/tlsf/blob/deff9ab509341f264addbd3c8ada533678591905/tlsf.c#L291-L341) · [Pool registration and removal](https://github.com/mattconte/tlsf/blob/deff9ab509341f264addbd3c8ada533678591905/tlsf.c#L980-L1043) |
| Fixed slots | The placed object contains its occupancy mask and in-object byte arrays. Allocation and return update the mask. |
| Host allocation | The linker wraps direct requests from the linked objects. The probe permits exactly one aligned caller allocation and one free of the backing. Any direct `malloc`, `calloc` or `realloc` call terminates the probe. The uninstrumented TLSF object imports only `__assert_fail`, `memcpy` and `printf` and defines no writable global symbols. The linked path uses a custom pool walker and valid placements. Wrappers do not observe allocations internal to libc or sanitizer runtimes. |

## Representation constraints

Keep the two-level size-class mapping and bitmap lookup available for the next bounded experiment. The pinned block layout is usable for complete manager-supplied resident pools. Free-list heads, links, physical back-links and the control sentinel retain absolute addresses. A copied backing could leave each of those pointing into the original image. Ordinary CoD offers can select an object or field whose preceding bytes are outside the offered extent, while upstream `tlsf_free` reconstructs its expected block header from the supplied payload address. [Block lookup and free](https://github.com/mattconte/tlsf/blob/deff9ab509341f264addbd3c8ada533678591905/tlsf.c#L411-L440) · [Return path](https://github.com/mattconte/tlsf/blob/deff9ab509341f264addbd3c8ada533678591905/tlsf.c#L1180-L1195)

The alternatives considered for stage 2 were owner-relative in-pool locators for complete supplied extents and same-owner external descriptors for ordinary objects and selected fields. The latter can retain TLSF's size classes and search while delegating extent fit and split policy to the descriptor implementation. The native code's split decision is localized in `block_can_split`, based on fitting a free-block header. A future per-instance remainder threshold belongs with that decision and would retain a hard layout minimum. Whole-pool registration consumes space for its own alignment and metadata and only applies to offers that can serve as complete pools. Separate descriptors instead need a bounded metadata reserve and a defined failure before publication. Stage 2 exercised the external descriptor option. The [bootstrap collection design](https://github.com/e-wrks/cod-lang/blob/v0.8.0/design/ReuseImplementationPlan.md#size-class-free-lists-for-the-bootstrap-collections) describes size-class selection and reuse in actual containers.

Evidence scope is single-threaded native LP64 placement, allocation, failure and cleanup. CoD ownership, manager root binding, external-offer registration, relocation, reallocation and the vector workload remain outside this run.

## Reproduction

Host Linux 6.12.118+deb13-amd64 x86-64. GCC 14.2.0 (Debian 14.2.0-19), GNU ld 2.44 and glibc 2.41. CoD design baseline `f78e599fc67a195a4f72f358cb021078530764ed`. Upstream TLSF `deff9ab509341f264addbd3c8ada533678591905`, BSD-3-Clause notice in its unmodified header.

Copy the probe to a scratch directory and obtain the pinned upstream source. Run these commands from the root of this repository.

```sh
set -eu
reuse_run=$(mktemp -d "${TMPDIR:-/tmp}/cod-reuse-tlsf.XXXXXX")
cp experiments/reuse/native_tlsf_probe.c "$reuse_run/"
cd "$reuse_run"
git clone https://github.com/mattconte/tlsf.git upstream
git -C upstream checkout --detach deff9ab509341f264addbd3c8ada533678591905
git -C upstream rev-parse HEAD
```

Run both builds and the allocation inventory checks:

```sh
set -eu
mkdir -p run
cc -std=c11 -O2 -I upstream -c upstream/tlsf.c -o run/tlsf.o
cc -std=c11 -O2 -Wall -Wextra -Werror -I upstream -c native_tlsf_probe.c -o run/probe.o
nm -u run/tlsf.o
nm --defined-only run/tlsf.o | awk '$2 ~ /^[bBdDgGsScC]$/ { print; unexpected=1 } END { exit unexpected }'
cc -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=aligned_alloc,--wrap=free \
  run/tlsf.o run/probe.o -o run/probe
./run/probe
cc -std=c11 -O0 -g -fno-sanitize-recover=all -fsanitize=address,undefined \
  -fno-pie -I upstream -c upstream/tlsf.c -o run/tlsf.san.o
cc -std=c11 -O0 -g -fno-sanitize-recover=all -fsanitize=address,undefined \
  -fno-pie -DREUSE_ASAN_GAPS -Wall -Wextra -Werror -I upstream \
  -c native_tlsf_probe.c -o run/probe.san.o
cc -no-pie -fsanitize=address,undefined \
  -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=aligned_alloc,--wrap=free \
  run/tlsf.san.o run/probe.san.o -o run/probe.san
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 ./run/probe.san
sha256sum native_tlsf_probe.c upstream/tlsf.c upstream/tlsf.h
```

Each executable exited 0 with this transcript. The sanitizer run emitted no diagnostics.

```text
PASS: arena=32768 control=6536 fixed=128 pools=304/1040/784 alignment=128
PASS: independent controls, 248/256 class boundary, 24-byte split,
      264-byte unsplit request, alignment, isolated exhaustion,
      same-address reuse, later pool registration/removal and guard gaps
PASS: one caller backing allocation and one return
```

```text
5c597d60bbecbf7294ed422484c81af1dea117bbe523fc06ab8488637ebe958e  native_tlsf_probe.c
2a0f8cfc9cfe6114ccdc6cf22339059440b16f1149b5107bead4ae4c3a0d50e2  upstream/tlsf.c
f7f73c48810ba60203095667c226e5a600a6ea0f69afba48efff6efbaa628d4f  upstream/tlsf.h
```
