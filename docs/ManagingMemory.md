# Managing Memory with Regions in CoD

A search finds a cheaper fare. The caller must be able to update that fare after the search has discarded every candidate. Where should the result live? **Give the caller the result cell and lend it to the search.** A reference into a frontier that the search releases on return would dangle.

This guide uses [CoD v0.8.3](https://github.com/e-wrks/cod-lang/tree/v0.8.3/spec). The [paper](../papers/CoarseGrainedOwnership.md) derives the ownership and retention bounds. The examples here show how to choose an interface, diagnose a bad grouping and check the cost. Compiler observations name the build used. The C models and production plans have separate scopes.

| What needs to change? | Where to start | What to verify |
| --- | --- | --- |
| Report an audit after an import | [Choose a result owner](#which-owner-should-carry-an-audit-result) | Delay the audit. Can the import workspace still retire? |
| Return a writable selection | [Run the fare example](#which-owner-supports-the-returned-reference) | Write through the selection after both temporary owners retire. |
| Refresh a graph with active readers | [Distinguish transfer from replacement](#owner-identity-target-identity-and-representation) | Check the old selection on success, failure and deferred cleanup. |
| Serve a large allocation | [Inspect free spans](#how-1-gb-free-can-fail-a-10-mb-request) | Record the largest aligned span before any fallback. |
| Recycle a slot | [Choose a reuse policy](#coarse-grained-ownership-and-fine-grained-reuse) | Identify the last use through every alias before overwriting it. |
| Compact or reopen an index | [Choose link width](#mixing-32-bit-and-64-bit-links-in-one-program) and [validate the image](#reopening-a-timetable-from-a-dbmr) | Measure both layouts and reject an incompatible schema. |
| Port an arena or shared node | [Compare Rust and CoD](#ownership-granularity-in-rust-and-cod) | Identify exactly what must survive the old graph. |

## Start with the events that end a lifetime

When must the service release one object while keeping another? An importer knows when validation ends. A routing engine knows when a search finishes. The client knows how long to keep an itinerary. Each decision can cover thousands of allocations.

A region groups objects under one release responsibility. Calls can read from one region, write into another and return a view of the result. Every borrow depends on its actual owner. A transfer passes responsibility for release while preserving the graph. The allocator determines how the released space can be used. [CoD v0.8.3 binding and access](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Storage.md#binding-access-and-placement) · [Ownership transfer](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Storage.md#payload-transfer-and-place-selection)

| Group | What belongs together | When its storage can be reclaimed |
| --- | --- | --- |
| Import workspace | Decoded records and temporary links needed to validate this revision | Validation has finished and the importer has built the durable index. |
| Timetable revision | Stations, routes, shared indexes and their internal links | The service retires this revision after its permitted readers have finished. Publication of its successor can happen earlier. |
| Search frontier | Candidates, scores and scratch paths for one search | The search finishes or unwinds. |
| Caller’s itinerary | Selected station keys, fares and the revision identifier needed to interpret them | The caller discards the result, possibly long after the search or revision ends. |

Neither a cycle in the route graph nor a hundred routes sharing one station require another release decision. The itinerary is different. If it shares a local region with the search frontier, the search cannot return a reference to it and then retire the frontier. The search can instead write into the caller’s result region. Transferring the whole frontier would retain every discarded candidate.

### Decide who owns cleanup

The program manages regions manually by choosing where to acquire them, what to place in them and when to pass responsibility on. Scope exit still releases a region the holder owns. For each API, write down which holder must clean up if the operation fails before entry, after entry or during delivery of the result.

For a search, let the service hold the timetable, the search hold its frontier and the client hold the result. Cancellation then releases the frontier without destroying the timetable. A caller-provided result has a different hazard. Writes already made to it can survive failure. If the caller requires the old fare on failure, finish all fallible checks before updating it, or prepare the new scalar separately and write it only on success.

### Check more than the usual retirement order

Write down the first point at which each group must give its storage back. Add one column for each meaningful alternative, including cancellation, a slow reader and a failed refresh. A trace of successful imports alone can hide a dependency on the last reader.

| Storage | Audit finishes at validation | Audit waits for review |
| --- | --- | --- |
| Decoded workspace | Validation | Validation |
| Audit summary | Validation | Review |
| Search index | Revision retirement | Revision retirement |

The first run makes it tempting to put the summary in the workspace. The second exposes the cost. If the importer must always reclaim the workspace at validation, give the summary a different owner before the audit mode is known. If the mode is known up front, the immediate path can share the workspace. [Why the order of decisions matters](../papers/CoarseGrainedOwnership.md#why-a-single-execution-can-mislead)

Next, follow every required stored link, in both directions. Mark everything that must share a backing. If a chain joins rows with different retirement events, either change the representation or budget for keeping the entire connected group until its last member can retire. Include links used only on error paths.

Several paths in a [directed graph admitting cycles (DCG)](https://github.com/e-wrks/cod-lang/blob/v0.8.3/docs/Glossary.md#dcg) may reach one target. Ordinary stored `ref` and `ptr` edges stay within one actual owner. Each stores an unsigned byte offset from that backing's base. Zero denotes absence for a nullable edge. A reference held outside the graph needs the actual owner as well as the selection. [Graph edges and backing movement](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Regions.md#graph-edges-and-backing-movement)

Across owners, the itinerary can carry station keys by value and resolve them against an explicitly selected revision. It can also copy the display names needed on a historical receipt. The key survives release of the old storage. The application defines how to handle a renamed or deleted station. [Cross-region relationships](https://github.com/e-wrks/cod-lang/blob/v0.8.3/design/GraphGrainedMemoryManagement.md#relationships-between-regions)

## Which owner should carry an audit result?

Suppose the audit outlives validation. Let W be the locally owned workspace and A a separately acquired result region held by the caller. An attempted implementation returns a `ref` to the summary in W and exits the scope that owns W. **The compiler must reject that escape.** The summary has no independent lifetime. Storing the same reference in a callback or a record would preserve its dependency on W. The borrowed reference cannot keep W alive.

| What the audit requires | Structured ownership decision | What the caller may use |
| --- | --- | --- |
| Totals and station keys for a report | Construct the summary in A, or copy its eligible scalar fields into A while W is live. Release W at the end of the import. | A view into A, for as long as its actual owner remains live and accessible. |
| Inspection of the original decoded graph | Transfer ownership of the whole workspace through an owning result, or keep W under a holder whose lifetime spans the inspection. | Views into the original graph under that live owner. The holder is responsible for the whole region and its eventual release. |

These two interfaces give different costs. With a separately owned summary, the workspace can be reclaimed on schedule. With an owning graph result, the holder retains the entire backing of W until release, however few fields the auditor reads.

**Put a cost on the choice.** Suppose a 1,000 MB workspace has finished its job and a 1 MB summary is needed for two more seconds. Keeping the whole region for the summary ties up an extra 2,000 MB-seconds of payload. If only a total and a handful of keys must survive, write them directly into the caller’s region. If the auditor must inspect the original graph, record who receives it and what closes it on cancellation.

**Returning a region.** The [compiler profile at `cod-seed` a11b07f](https://github.com/e-wrks/cod-seed/blob/a11b07f1c5dc340d33bdd56b2e7dfdded577753e/booter/docs/CompilerPipeline.md#bounded-regional-array-fit) covers transfer to a fresh local holder and selected consuming calls. Returning the workspace as an owning result falls outside that profile.

## Which owner supports the returned reference?

The caller has a fare of 85. The search proposes 80 under a ceiling of 90. After the update both the candidate and the result hold 80, so reading the number alone cannot identify the returned cell. The caller writes through the reference after `search` has released both temporary regions.

Run [Fare.cod](examples/Fare.cod) with either booter built at [`6c8cffd`](https://github.com/e-wrks/cod-seed/commit/6c8cffd9e00a5a7ca128e8c5422f73649495ea55). From the repository root, use a temporary project so the two negative controls below can be tried without editing the example.

```sh
project=$(mktemp -d)
mkdir -p "$project/.cod/packages"
cp docs/examples/Fare.cod "$project/Fare.cod"
(
    cd "$project" || exit 1
    cod-booter --check-declarations Fare.cod && cod-booter --run Fare.cod
)
```

The helper below takes three owner parameters. The caller gives the result a longer lifetime than the two inputs. The two excerpts below omit only the `@print` import and the `Cell` declaration from the complete source.

```cod
func keep_lower_fare(ref best:UInt64 in Result,
                     candidate:const UInt64 in Search,
                     ceiling:const UInt64 in Timetable)
    -> ref UInt64 in Result
    ∀[const owner Result, const owner Search,
      const owner Timetable] {
    if (candidate <= ceiling && candidate < best) {
        best <- candidate
    }
    return best
}

func search(ref best:UInt64 in R) -> ref UInt64 in R
    ∀[const owner R] {
    own region s:Cell <- make region { value <- 80 }
    own region t:Cell <- make region { value <- 90 }
    return keep_lower_fare(best, s.value, t.value)
}
```

The caller keeps the result owner `r` live. A copy of 80 in another cell would pass the first assertion and fail the last one.

```cod
proc check() -> void {
    own region r:Cell <- make region { value <- 85 }
    ref answer = search(r.value)
    assert answer == 80 && r.value == 80
    behave @print(answer)
    answer <- 81
    assert r.value == 81
    behave @print(r.value)
}
check();
```

Using the same owner parameter for two inputs requires the same actual owner. Distinct binders allow independently acquired owners and also permit the same owner where access allows it. A `const owner` supplies no allocation authority. Writing to the existing writable `best` cell needs none. [Declaration clauses](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Calls.md#declaration-and-call-clauses) · [Owner and target access](https://github.com/e-wrks/cod-lang/blob/v0.8.3/design/RegionalOwnership.md#owner-constness-and-allocation)

**Observed result.** The first booter and its checked successor each printed `80` and then `81`. Start each variant from the original file. For the writable case change the second formal to `ref candidate:UInt64 in Search`. For the wrong-owner case change only `return best` to `return candidate`. Check declarations for all four cases. Run the two accepted cases.

| Candidate access | Return expression | Declaration check | Printed values |
| --- | --- | --- | --- |
| Readonly | `best` | Accepted | 80 then 81 |
| Writable | `best` | Accepted | 80 then 81 |
| Readonly | `candidate` | Rejected, code 5 | — |
| Writable | `candidate` | Rejected, code 5 | — |

The readonly candidate has both the wrong access and the wrong owner. Making the candidate writable removes one possible cause. Returning it still fails, while returning `best` with the same formals works. Both rejections report the generic diagnostic `operand checking failed (code 5)`. The change in one operand isolates the owner mismatch. The diagnostic alone cannot do that.

### What a saved fare action must retain

Run the fare helper as the last step of a saved search. It returns a reference to the caller’s result cell. At that point both the frontier cell and the result cell contain 80. Retiring the frontier distinguishes a receiver that kept the selected result from one that kept the candidate. A correct composition preserves the result owner and its original selection through forwarding. The receiver may live in a separate plan owner and take all three live roles as invocation arguments. Storing a cross-owner edge in the plan would violate the graph contract.

Changing the result after the search distinguishes the returned loan from an independent fare value. If the plan lives in a graph, executable identity is stored by tag. Resolving that tag selects code. The invocation still has to supply the actual live owner for each borrowed input. [Executable identity](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Regions.md#executable-identity-in-graph-nodes) · [Action receivers and image-local types](https://github.com/e-wrks/cod-effects/blob/8dd14fcd6d571993f6d51d3a8c7ef389eee37f28/applications/monad/protocol.md#image-local-type-references-across-two-cfe-executables)

## Owner identity, target identity and representation

An editor may keep the same variable name while changing the region it owns. Conversely, an allocator can change a graph’s address while preserving every selection. To decide whether a borrow survives, follow the actual owner and the target separately.

| Operation | What happens to the original dependency |
| --- | --- |
| Grow private backing under the same owner | Stored offsets retain their meaning. Resolve the original selection through the current base. |
| Transfer responsibility for the same live region to another local holder | The source owning name is consumed. A view can remain usable where the same actual region is still live and accessible under the transfer rules. |
| Replace a region, including by a consuming resize | The old owner ends. Obtain new views from the replacement, even if the allocator reuses the numeric address. |
| Copy an eligible scalar into a different live owner | The destination cell has its own lifetime. Its bits can remain useful after the original target has gone. |

[Local same-region transfer](https://github.com/e-wrks/cod-lang/blob/v0.8.3/design/RegionalOwnership.md#local-view-validity-after-ownership-transfer) · [Consuming resize](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Regions.md#graph-edges-and-backing-movement)

For a managed borrow, the [compiler design](https://github.com/e-wrks/cod-seed/blob/a11b07f1c5dc340d33bdd56b2e7dfdded577753e/design/OwnerRelativeReferences.md#layout-belongs-to-the-selected-target) keeps the actual owner, byte offset and physical layout together. If a later argument grows the backing, the first argument still designates the field selected earlier. Resolve its address only for the immediate access. A callback borrowing a live slot sees a later rebind. A saved selection continues to designate the original target and observes later writes to it. Neither can extend the target’s lifetime. These obligations apply independently of [the pre-2.0 restriction on escape analysis](https://github.com/e-wrks/cod-lang/blob/v0.8.3/design/ProductionCompilerRoadmap.md#deciding-how-much-analysis-to-implement). [Preparing a selection](https://github.com/e-wrks/cod-seed/blob/a11b07f1c5dc340d33bdd56b2e7dfdded577753e/design/OwnerRelativeReferences.md#no-early-address-preparation) · [Live lexical access](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Calls.md#direct-lexical-access)

### Replace a revision without saving a stale loan

**Coverage.** The following example illustrates the language contract. At [`6c8cffd`](https://github.com/e-wrks/cod-seed/commit/6c8cffd9e00a5a7ca128e8c5422f73649495ea55) both booters reject the replacement itself as outside the compiler profile. That rejection cannot establish detection of a later invalid read.

When the timetable editor [replaces the region held by `r`](https://github.com/e-wrks/cod-lang/blob/v0.8.3/design/RegionalOwnership.md#replacing-an-occupied-region-owner), the old revision stays live while the editor reads its number to construct the next one. The editor needs a copy of that number to compute the difference after replacement.

```cod
region Revision { number:UInt64 }

proc advance() -> UInt64 {
    own region r:Revision <- make region { number <- 7 }
    ref prior:UInt64 in r = r.number
    val saved <- prior

    r <- make region Revision { number <- prior + 1 }

    ref current:UInt64 in r = r.number
    return current - saved
}
```

On success, `advance()` returns 1. The right-hand side reads 7 through `prior`. Delivery into `r` releases the old region exactly once and installs the new region with number 8. The value in `saved` remains 7. Writing `return current - prior` instead would require a read from the retired region, so the compiler must reject it.

If construction fails before delivery, the original region and its loans remain live because this right-hand side only borrows it. A call that consumes the original region during evaluation ends the caller’s ownership at call entry, even if the call later fails.

The original region must remain live on every path reaching a read of `prior`. If just one branch replaces `r`, an unconditional read after the branches rejoin is invalid. The same rule applies when a [deferred call](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/ResultsAndCleanup.md#deferred-registration-and-execution) runs. Registering the call while `prior` is valid cannot extend the loan past replacement.

### Follow the selection through a graph edit

Two route edges in revision A can point at the same station. Both views stay valid while A is held and accessible, including while the editor builds B. Releasing A ends both dependencies. If the editor saved the station key by value, it can look up that key in B, accept a fresh selection on a unique match, or clear the selection if the station was removed. The same key or relative byte offset in both revisions says nothing about the lifetime of the old view. Publishing B elsewhere can leave a reader's independently acquired snapshot of the older revision live until that reader releases it.

**Review the failure path.** Mark the last operation before ownership changes hands. For a borrowing initializer that fails, the old owner must still be available. For a consuming operation that has entered the callee, the caller cannot recover its old loan by catching an exception. Check deferred readers at the time they run.

## How 1 GB free can fail a 10 MB request

The importer needs a single, virtually contiguous 10 MB output buffer. Consider a backing allocator with a fixed 1,125 MB address window. It cannot grow, map the request elsewhere, or move live regions in this experiment. Use decimal units (1 GB = 1,000 MB), whole-MB aligned payloads and no header overhead. The two programs receive **the same domain allocations in the same order**. They differ in the region acquisitions made at the backing layer. Each region occupies one contiguous extent, and releasing its owner makes the entire extent immediately reusable in this model.

1. For each of 125 route groups, produce 8 MB of temporary decoded data, then 1 MB of catalog data. Validation needs all decoded data until the end of the import. The catalog must remain available afterwards. At peak, both programs occupy all 1,125 MB.

2. In the first program, each route group has its own 8 MB workspace region and 1 MB catalog region, acquired in that order from the backing allocator. At validation completion, release all 125 workspace owners and keep the 125 catalog owners. In the second, acquire one 1,000 MB workspace region and one 125 MB catalog region. Place the same domain data in their respective regions as it arrives. Release the single workspace owner at validation completion.

3. Request the 10 MB buffer and observe what this allocator can supply.

| Placement for those requests | Reusable space after validation | Largest available span | 10 MB request |
| --- | --- | --- | --- |
| Separate region pair per route group, acquired in arrival order | 125 holes × 8 MB = 1,000 MB | 8 MB | Fails |
| One workspace region and one catalog region for the import | One released workspace extent of 1,000 MB | 1,000 MB | Succeeds, leaving 990 MB in the extent |

As a control, keep all 250 regions and reserve adjacent extents for the 125 workspaces. An allocator that coalesces neighboring holes can now satisfy the request after release. This distinguishes a placement effect from simply having fewer owners. [Derivation](../papers/CoarseGrainedOwnership.md#how-1-gb-free-can-fail-a-10-mb-request)

This is external fragmentation in the address space available to the request. A contiguous virtual buffer can map to scattered physical pages. A process with room for another mapping might satisfy the request elsewhere. Distinguish the largest usable virtual span from total free bytes and record any fallback. [Virtual address spaces](https://learn.microsoft.com/en-us/windows-hardware/drivers/gettingstarted/virtual-address-spaces) · [Investigating memory issues](https://learn.microsoft.com/en-us/archive/msdn-magazine/2006/november/clr-inside-out-investigating-memory-issues)

### What survives a level change?

In *24: The Game* on the PS2, allocations made together often had different release times. Fragmentation could prevent allocation with about 1.5 MB still free. When the small heap filled, requests spilled into the main heap. End-of-level checks also flagged arrays that kept capacity after their contents shrank. [Steven Tattersall's account](https://clarets.org/steve/work/Memory%20debugging%20on%2024.html) explains why the team examined allocation histories at known points.

A CoD developer can place level data in a distinct region and cap its total logical backing with `max_backing_size`. A request beyond that ceiling raises `RegionCapacityExceededError`. Handling it at the level allocation site lets the application identify the exhausted budget before choosing a fallback. A `capacity_hint` only guides reservation. Host allocation can fail below the ceiling. [Region options](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Storage.md#region-construction-options) · [Allocation failures](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/BuiltinModules.md#standard-exceptions-and-output)

To look for leaks, check which owners retired at successive level exits and whether capacity in the survivors stabilizes. A single load peak can hit the same ceiling as accumulated scratch allocations. Keeping every old level owner alive can exhaust the process while each stays inside its limit.

## Coarse-grained ownership and fine-grained reuse

What should the importer do with its 10 MB output buffer once the last reader has finished? The answer depends on who needs the space next.

- **Release it with the rest of the work.** If the buffer and the other output data retire together, they can share a region.
- **Reuse it within a live region.** If the importer regularly needs another buffer, it can offer the old storage to a reuse manager through `.spare`. A later request that fits can use those bytes. The region still holds the capacity.
- **Release it independently.** A dedicated `own region` lets the importer return the buffer’s backing to the allocator while the catalog stays live. The importer can lend access while the buffer lives. An ordinary stored edge from another region cannot point into it. [Regional edges](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Regions.md#graph-edges-and-backing-movement)

Several [reuse managers](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/BuiltinModules.md#manager-selection-and-field-policy) can serve one backing. Each manager’s persistent metadata and the storage it manages belong to the same actual owner. An allocating collection keeps its selected manager across growth, even if the root later names another.

In the [reuse experiment](../experiments/reuse/README.md#inputs-and-observations), two independent two-level segregated fit (TLSF) controls and a three-slot manager shared 32,768 bytes. While pool A was exhausted, pool B satisfied a 56-byte request. Retiring the entire backing at that point would have destroyed live data in B. Pool exhaustion and owner retirement answer different questions.

**Which bytes may the manager repurpose?** A [deque pop](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/libraries/Collections.md#detached-deque-items-and-vector-slot-loans) detaches a link and returns a reference to a separate item slot. The next push may reuse the link while the caller still reads the item. The caller may offer the item separately once its uses end. The item type’s field policy determines which children to offer with it.

A manager can record an offer in separate metadata or overwrite the old object with a free-list link. That first overwrite already constitutes [destructive reuse](https://github.com/e-wrks/cod-lang/blob/v0.8.3/design/RegionalOwnership.md#fitting-and-reusing-storage). Under CoD v0.8.3 the author must ensure that no one subsequently accesses the displaced object through an old reference. Such an access has undefined behavior even if the region is still live.

**Reuse policies.** The [bootstrap workloads](https://github.com/e-wrks/cod-seed/blob/a11b07f1c5dc340d33bdd56b2e7dfdded577753e/design/BackingAndConstruction.md#implementation-and-limits) cover manager rebinding and reuse of detached deque links. The [booter profile](https://github.com/e-wrks/cod-seed/blob/a11b07f1c5dc340d33bdd56b2e7dfdded577753e/booter/docs/CompilerPipeline.md#bounded-regional-array-fit) leaves general recursive traversal by `.spare` open.

Before offering a slot, check outstanding iterators, saved callbacks and deferred cleanup for references into its payload. If you cannot establish their last use, keep the storage until the owner retires. An extra allocation can be cheaper than maintaining a separate lifetime protocol for a rarely reused slot.

### When a resource outlives its container

The [production widget plan](https://github.com/e-wrks/cod-lang/blob/v0.8.3/design/ProductionWidgetOwnership.md#independent-backing-for-each-collection) illustrates a limit of grouping. An editor moved to a background dictionary must survive the closing of its panel. The panel releases its remaining subtree. Transferring the editor passes its one disposal obligation to the dictionary. Dropping an owning removal result instead disposes the editor.

Under this plan, each `here_vector`, `here_set` or `here_dict` that the application constructs has its own backing. It can grow and release that backing independently of sibling collections and the graph holding editor state. They may share an allocator. A fixed-size lexical view follows the collection across growth without acquiring a cleanup obligation. On scope exit the owning collection disposes its remaining members before releasing its backing. The owning Application must remain live through disposal.

**Lexical resource collections.** The [widget plan](https://github.com/e-wrks/cod-lang/blob/v0.8.3/design/ProductionWidgetOwnership.md) targets the production compiler and libraries. The seed and booter do not implement this plan.

## Link width and relocation

### Mixing 32-bit and 64-bit links in one program

The timetable can keep compact 32-bit pointers even when the frontier needs 64-bit links. CoD gives each graph its own width at construction. The same call can traverse both graphs.

An intrinsic region defaults to 32-bit links. `make region(64:UInt64 -> ptr_bits) { ... }` selects wider links for that instance. The 32-bit limit is 2³² bytes **per backing**, including the header, roots, padding and data. Growth never widens existing edges. Growing beyond that limit requires constructing a wider graph. Lexical graphs choose their width separately. Scalar and array index types keep their declared widths. [Region construction](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Storage.md#region-construction-options) · [Graph layout](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Regions.md#graph-edges-and-backing-movement)

The [CoD comparison workload](https://github.com/e-wrks/cod-seed/blob/a11b07f1c5dc340d33bdd56b2e7dfdded577753e/workloads/level-2/knowhow/ConditionalOwners.cod) compares a parcel from one region with a weight limit from another, then swaps the regions’ widths. The first and rebuilt booters at [a11b07f](https://github.com/e-wrks/cod-seed/commit/a11b07f1c5dc340d33bdd56b2e7dfdded577753e) printed `41 42 43` for each direction. Their emitted code shows why the [two records](https://github.com/e-wrks/cod-seed/blob/a11b07f1c5dc340d33bdd56b2e7dfdded577753e/workloads/level-2/knowhow/capabilities/Capacity.cod) benefit differently.

| Record in the comparison | 32-bit graph | 64-bit graph |
| --- | --- | --- |
| `Parcel` with two links followed by `UInt64` | 16 bytes, value at byte 8 | 24 bytes, value at byte 16 |
| `Limit` with `UInt64` followed by one link | 16 bytes including padding | 16 bytes |

These are record reservations in the generated code for this build. Reading the weight at one fixed offset would fail in one run. The reader uses the parcel owner’s width.

V8 [added pointer compression](https://v8.dev/blog/v8-release-80) to represent tagged heap values in 32 bits on 64-bit systems. The team [measured](https://v8.dev/blog/pointer-compression#results) up to 43% less V8 heap memory and up to 20% less desktop renderer memory in browsing tests. Link width affects only part of a process. Even within an object, padding can absorb the saving, as the [Oilpan team](https://v8.dev/blog/oilpan-pointer-compression) observed in Blink.

## Whole-graph relocation

A local ownership transfer changes who must release the graph. Relocation changes its base address. CoD can move a timetable as a unit because each ordinary edge stores a byte offset into the same backing. If two routes reach a shared station at byte offset `d`, each stores `d`. At a different base both resolve to `new_base + d`. Shared targets and cycles survive without rewriting a single edge. This works when the [whole layout moves intact](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Regions.md#graph-edges-and-backing-movement). Moving the station alone would change its offset.

The [native C model](../experiments/reuse/representation/README.md#relocation-and-metadata) copied the used portion of a 4 KiB image to a different address and recovered both reuse managers. The free lists retained their order, and an array in use still held 42.

Account for the metadata needed to preserve those links. On the LP64 host, the model’s two root locators used 32 bytes, two manager records used 48 bytes and five descriptors used 240 bytes. A single 48-byte descriptor exceeded the size of the 33-byte field it could offer for reuse.

### Reopening a timetable from a DBMR

The importer can build a timetable once and [publish](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Regions.md#publishing-a-private-graph) the completed index as an immutable **disk-backed memory region (DBMR)**. After a restart, the routing service can map that version for reading and traverse the existing index. Each route already points to its stations, so the service can skip allocating stations and reconstructing the links between them.

Two services can map the same file at different addresses. Each [open](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Regions.md#dbmr-acquisition-modes) uses the correct link width, validates the image against the expected schema and gives the reader its own mapping and owner. A search can finish on revision A while new searches open B under a fresh name. Closing one mapping ends that reader’s loans. Other readers can finish independently.

An unchanged offset can still lead a reader to misinterpret a field if the layout changes. The [compiler’s DBMR workload](https://github.com/e-wrks/cod-seed/blob/a11b07f1c5dc340d33bdd56b2e7dfdded577753e/workloads/level-2/declaration-identities/README.md#open-a-saved-desk) checks reopening at both link widths and rejects a change that swaps two fields while preserving both the record size and the type identity.

**Record the width alongside the schema.** The caller must supply the correct width when opening an image. Trying one width and falling back to another on failure violates the [open precondition](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Regions.md#dbmr-acquisition-modes). Resolve the version and width before opening the image.

**Check a migration before publishing.** Open a copy using its declared width and original schema. Compare the old and rebuilt query results, including shared targets. Publish under a fresh name only after the new reader succeeds. Keep the old mapping until the last old reader finishes.

### Sending a batch of searches in a network packet region

**Packet regions.** Swarm execution and typed network channels belong to the [production compiler plan](https://github.com/e-wrks/cod-seed/blob/a11b07f1c5dc340d33bdd56b2e7dfdded577753e/design/BootstrapAndProduction.md#agreed-production-direction). The network transport remains open. The examples here establish no network performance result.

A coordinator can send a batch of searches to a worker that already has the timetable. The **packet region** can contain several requests that point to one list of stations closed for maintenance. The sender includes the list once. Station keys and a revision identifier let the worker consult its local index, so the timetable itself can stay off the network.

Under the [typed `chan` contract](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Concurrency.md#typed-messages), the packet is a self-contained ordinary region. The [network design](https://github.com/e-wrks/cod-lang/blob/v0.8.3/design/ActorChannels.md#regional-transport-over-akcp) lets its bytes arrive in many pieces. The receiving Actor sees the complete validated region or nothing from that transmission. With compatible layouts, the worker follows each request’s offset from the received image’s base to the same list. It can release the entire batch after processing and keep the mapped timetable for the next batch.

A swarm region remains the responsibility of its original swarm when a child go process receives the binding at launch. Only ordinary regions can travel through compatible channels. [Swarm ownership and transfer](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Concurrency.md#ownership-and-transfer)

Relocation saves the receiver the work of rebuilding these links. [Packet framing and layout agreement](https://github.com/e-wrks/cod-lang/blob/v0.8.3/design/DomainLanguageDesign.md#dl-04) remain open design questions. The in-memory relocation experiment leaves network I/O, copying between hosts and validation costs unmeasured. An application that needs confirmation of delivery must also arrange a reply.

### Three independent checks

The offset tells the receiver where to look. The schema tells it how to interpret the bytes. An acquired owner determines how long it can use them. A matching offset cannot repair a changed layout. Passing a layout check cannot revive a reference held by a reader that has already closed its mapping.

## How to evaluate a long-running service

Replay identical imports, searches and buffer requests under one capacity budget. Compare the deployment allocator’s default placement with placement by region. Exercise overlapping revisions, early reader exits and both audit interfaces. Check for identical itineraries before comparing resource use.

Before each large request, record the total reusable bytes and largest aligned span. Count failures and successful fallbacks. At each retirement event, record live owners and the capacity they retain for obsolete data. Measure peak reserved and committed memory, resident set size and allocation and retirement latencies separately. An allocator may cache a released extent without returning its pages to the operating system.

| Observation | What to check next |
| --- | --- |
| Total free bytes rise, but a large request still fails | Inspect alignment and the largest free span in the requesting allocator. Repeat with fallback disabled. |
| The region stays live and most of its contents are obsolete | Trace the last required result and any stored path that ties it to the workspace. Estimate excess byte-seconds. |
| All owners retire on time, but resident memory stays high | Check cached extents, committed pages and allocator return policy. |
| One manager fails while another continues serving requests | Inspect the selected pool, descriptors and slot sizes before raising the region limit. |
| Peak usage rises during refresh | Measure overlap between the new image under construction and the old image’s last reader. |

## Ownership granularity in Rust and CoD

A timetable editor compares two versions of a station and prepares to retire revision A. If a route in revision B still needs the station from A, how much of A must survive?

Rust and CoD both use ownership tracking. The difference that matters here is the unit to which the programmer attaches the release obligation. A common borrow lifetime says how long two references can be used together. It leaves open whether their targets share storage or must retire together.

Rust gives the programmer several choices. At the scale of one record, a caller can [move out an eligible field](https://doc.rust-lang.org/rust-by-example/scope/move/partial_move.html) and keep it after the remaining fields drop. At the scale of a compilation, the [Rust compiler](https://rustc-dev-guide.rust-lang.org/memory.html) groups interned types in long-lived arenas. The table uses [`typed-arena` 2.0.2](https://docs.rs/typed-arena/2.0.2/typed_arena/) as one concrete arena design.

| Question | Rust with `Box` or `Rc` | Rust with `typed-arena` | CoD regional graph |
| --- | --- | --- | --- |
| Who owns a node? | One [`Box`](https://doc.rust-lang.org/std/boxed/index.html) or a set of strong [`Rc`](https://doc.rust-lang.org/std/rc/) pointers | An arena of nodes of one type | A region that can hold many node types |
| What triggers reclamation? | Dropping the box or the last strong `Rc` drops the value. | Dropping the arena destroys its remaining values. | Releasing the region returns the backing. [Reuse](#coarse-grained-ownership-and-fine-grained-reuse) can happen earlier. |
| What happens to cycles? | Strong `Rc` cycles retain values. A `Weak` link can break the cycle. | Borrowed links can form cycles within the arena. | Cyclic links add no release obligations. |
| How do nodes share a lifetime? | An enclosing value can [drop its owned fields](https://doc.rust-lang.org/reference/destructors.html) together. | The arena bounds the lifetime of all its nodes. | The graph retires as a unit. A [local transfer](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Storage.md#payload-transfer-and-place-selection) passes responsibility for release to the new holder. |
| What proves a common owner? | A shared lifetime can cover distinct allocations. | Two `&'a T` references can come from different arenas. | Repeating `in O` requires the same actual owner. |
| Can growth move existing nodes? | Allocating another box leaves existing nodes in place. | [New chunks](https://docs.rs/typed-arena/2.0.2/src/typed_arena/lib.rs.html#550-562) leave earlier nodes in place. | Private backing can move while stored offsets stay valid. |
| Can the [whole graph relocate](#whole-graph-relocation)? | No built-in relocation. Libraries such as [`rkyv`](https://rkyv.org/architecture/relative-pointers.html) provide relative links in an archive. | No built-in relocation. One option is to store node indices in an [`rkyv` archive](#query-ergonomics-with-rkyv-and-cod). | The live graph already has relocatable links for DBMRs and compatible packet regions. |
| How wide are links? | A box pointing to a sized node occupies one pointer. | References to sized nodes have [the platform’s pointer width](https://doc.rust-lang.org/reference/type-layout.html). | Each region selects [32- or 64-bit offsets](#mixing-32-bit-and-64-bit-links-in-one-program). |

**Comparing the stations.** Rust can give both inputs a [common borrow lifetime](https://doc.rust-lang.org/book/ch10-03-lifetime-syntax.html) covering the call. In CoD, the comparison can take independent owner parameters. Repeating an [owner parameter](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Storage.md#binding-access-and-placement) would rule out this call when A and B occupy distinct regions.

**Keeping the station.** If the station is independently owned through `Rc`, the route can clone that pointer. The station and anything it owns survive. The editor can release the rest of A. A reference borrowed from A’s arena cannot serve the route after the arena is dropped. In CoD, an ordinary [stored edge](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Regions.md#graph-edges-and-backing-movement) in B must already select a target in B, even while A is live. The editor can resolve a key in B or copy the historical details it needs. Continued access to the original station requires keeping its region live.

**Choosing compact links.** Rust’s [`petgraph::Graph`](https://docs.rs/petgraph/0.8.3/petgraph/graph/struct.Graph.html#graph-indices) uses `u32` indices by default and offers `usize` for larger graphs. The index type is part of the graph type. CoD selects the byte offset width at region construction. Two instances of the same schema can therefore use different link widths in one call.

### Query ergonomics with rkyv and CoD

Consider the [catalog workload](https://github.com/e-wrks/cod-seed/blob/a11b07f1c5dc340d33bdd56b2e7dfdded577753e/workloads/level-2/native-saved-catalog-rows.cod). A query follows a row’s link to an array and reads its length. Can the importer and a later reader use the same query?

**Rust with `rkyv`.** In the [standard derive example](https://docs.rs/rkyv/0.8.18/rkyv/fn.access.html), the writer derives `Archive` and `Serialize` and produces bytes with `to_bytes`. The reader uses `access` to validate and borrow the archived value directly. A corresponding `Row` would normally have a distinct [archived representation](https://rkyv.org/architecture/archive.html), `ArchivedRow`. The reader can inspect its fields without rebuilding a native row. To share a query written for `&Row`, the author can factor the operations it needs into a trait implemented by both types.

**CoD with a DBMR.** The importer builds the row directly in the region’s relocatable layout. A readonly helper taking `ref row:const Row in O` under `const owner O` can read `row.rows.size` in both calls. Before publication the caller lends `draft.current`. After reopening it lends `opened.current`. The declared row type stays the same. Each call supplies its own actual owner and lifetime.

The separate archive type lets a Rust author choose a representation tailored to readers. [`rkyv` 0.8.18](https://docs.rs/rkyv/0.8.18/rkyv/) supports shared pointers and defaults to acyclic structures. CoD accommodates cycles directly within one region. The convenience of a common row type depends on layout compatibility. If the layout changes incompatibly, a [migration](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Regions.md#migrating-a-dbmr-between-stable-branches) can read the old schema and publish a new image.

**DBMR migration.** The [bootstrap reader](https://github.com/e-wrks/cod-seed/blob/a11b07f1c5dc340d33bdd56b2e7dfdded577753e/design/StoredGraphs.md#implementation-and-limits) checks compatible layouts and selected saved actions. Resolving two stable branches in one migration program is production toolchain work.
