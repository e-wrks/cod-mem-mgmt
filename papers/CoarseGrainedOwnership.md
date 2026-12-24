<a id="coarse-grained-ownership-for-relocatable-object-graphs"></a>
<a id="which-references-survive-replacement-of-a-region"></a>
<a id="choosing-which-allocations-retire-together"></a>
<a id="coarse-grained-ownership-tracking"></a>

# Memory Management at the Right Granularity — Coarse-Grained Ownership Tracking

Compl Yue

## Abstract

How many release obligations does a program need if it must reclaim each object as soon as the application is done with it? We study manually managed regions with ownership tracking. For a fixed set of objects and a family of executions, two objects may share a release obligation exactly when their required retirement events agree in every execution, provided that the representation permits the grouping. This gives a unique coarsest exact partition. We characterize when stored references make exact retirement impossible and derive a tight bound on the resulting excess retention. In CoD, a call can borrow from several regions while tying its result to one owner. Finally, we show why even exact retirement leaves fragmentation open. Two placements with the same peak payload and 1,000 MB free admit largest requests of 8 MB and 1,000 MB respectively.

## From a stack of regions to ownership tracking

Tofte and Talpin [1] infer allocation and deallocation for a stack of regions. Consider a service that opens timetable A, opens B, closes A and finally closes B. The two lifetimes overlap without nesting. On a single stack holding both regions, B blocks the release of A. Two independent holders can retire A as soon as its last reader finishes.

Crary, Walker and Morrisett [2] showed how static capabilities can support nonlexical region lifetimes. Cyclone [3] combines programmer control over regions with static checks. Berger, Zorn and McKinley [4] measured the cost of retaining dead objects in regions and explored individual deallocation within them.

CoD [5] continues this line of work with **manually managed regions and ownership tracking**. The programmer chooses which objects belong together and who holds the region. A holder releases a region it still owns on scope exit. A transfer passes that obligation to another holder. A borrow selects a target without acquiring the obligation or extending the region’s life.

Once release order can follow the application, a design question remains. Which objects can share one obligation without delaying reclamation? We answer it for whole-region release, then separate the effects of grouping from those of address placement.

<!-- page -->

## Start with the events that end a lifetime

Fix a nonempty finite set of objects already allocated at a common observation point. Each allowed execution *s* specifies a retirement event *r(x, s)* for every object *x*. This is the first boundary at which the application requires the storage back. All required uses, including cleanup reads, finish by that boundary. Events within an execution are totally ordered. Several objects can retire at one event.

A design fixes one partition of the objects across all executions. Each block is one region with one release obligation. We allow release at any designated boundary and exclude copying, migration, object-level reuse and other placement limits. A schedule is **safe** if it releases no object early and **exact** if it releases every object at its required event. The application observes these events as they occur. We count regions at the observation point, regardless of who later holds them.

### Theorem 1. The minimum number of regions

Write *x ~ y* when *r(x, s) = r(y, s)* for every allowed execution *s*. In the absence of stored-edge constraints, an exact schedule exists for a partition if and only if every block lies in one equivalence class of *~*. The number of classes is the minimum number of regions. The classes form the unique coarsest exact partition.

**Proof.** Equality in every execution is reflexive, symmetric and transitive. If a block contains two inequivalent objects, choose an execution in which one must retire first. Releasing at that event is early for the other. Releasing later misses the first deadline. Thus every exact partition refines the classes. Conversely, within a class every member has the same event in the current execution. Release the class at that event. This gives an exact schedule with one region per class. Splitting a class also works. Any different exact partition must split at least one class and hence uses more regions.

### Why a single execution can mislead

An import finishes at event 1. An audit may finish immediately or wait until event 3. An index always retires at event 3.

| Object | Immediate audit | Delayed audit |
| --- | --- | --- |
| Import workspace | 1 | 1 |
| Audit result | 1 | 3 |
| Index | 3 | 3 |

Each execution has only two distinct retirement events. The three rows differ, so any fixed exact design needs three regions. A design allowed to choose placement after learning the audit mode could use two. The order of those decisions matters.

<!-- page -->

## What a stored edge forces the program to keep

In CoD an ordinary stored `ref` or non-null `ptr` must select a target in the same actual owner [5]. Draw an undirected edge for every pair that this rule requires to share a region in any allowed execution. Direction drops out because sharing an owner is symmetric. Include all executions because the partition is fixed. Assume these equalities are the only additional grouping constraints.

**Corollary.** Exact retirement is possible if and only if every connected component lies inside one class of Theorem 1. When possible, the minimum is unchanged.

**Proof.** Along any path the same-owner equalities compose. Every feasible partition therefore keeps each component intact. A path joining distinct classes contradicts Theorem 1. Conversely, if every component lies in one class, grouping by class respects every edge and achieves the bound. A cycle within a class adds no obligation. One edge across classes suffices to defeat exactness.

### Theorem 2. The least excess retention

Fix an execution and assign increasing times to its distinct events. Let *t(x)* be the required retirement time and *w(x)* the positive payload size of *x*. For a component *C*, let *T(C)* be the latest *t(x)* among its members. Measure excess retention in byte-seconds, counting each payload from its required time to its actual release.

Among all partitions that respect the edges and all safe schedules, the minimum excess retention is the sum of the following contributions, one per object *x*.

**Excess for x** = *w(x)* × (*T(C)* − *t(x)*), where *C* contains *x*.

**Proof.** All members of *C* must remain together until its last required time. Each object therefore contributes at least the displayed quantity. Release each component as its own region at *T(C)*. This attains all lower bounds simultaneously, using the same partition in every execution. If two components have different latest events, merging them delays the earlier one. Its positive payload makes the increase strict. Components whose latest events agree in every execution can be merged at no cost in this model.

**Example.** A 1,000 MB workspace is no longer needed at second 1. A 1 MB audit record is needed until second 3. A workspace link to that record, needed only during the import, forces both into one region. The workspace incurs 1,000 × (3 − 1) = 2,000 MB-seconds of excess retention. Transferring the region leaves that cost unchanged. Writing the total through a temporary borrow instead of storing a link removes the constraint and permits separate retirement.

<!-- page -->

## Owner identity, target identity and representation

A transient borrow need not add an edge to the graph above. Suppose a helper borrows a writable fare in owner R, a candidate in S and a ceiling in T. It may copy the lower eligible price into the fare. Its contract promises a reference in R. Assume independent owners, no destructive reuse and a caller with continued write access to the fare in R after S and T retire.

**Claim.** Returning the original fare selection preserves the caller’s ability to update that cell after the call. Returning the candidate cannot implement this contract for all permitted calls.

**Proof.** The first selection depends only on R. Writing its scalar value changes neither the owner nor the selected cell. In the second case, take S distinct from R and retire S before the caller’s next write. The candidate selection has lost its owner. Equal prices and even equal byte offsets cannot establish the required identity. Granting write access to the candidate does not change this counterexample. Even within R, returning a different cell of equal value would violate the stronger promise to update the original fare.

## How 1 GB free can fail a 10 MB request

Exact retirement leaves the order of extents in virtual memory undetermined. Consider *n* groups, each producing *t* temporary bytes and then *c* retained bytes. All three parameters are positive integers. All temporary data retire at validation, all retained data later. A fixed window of *n(t + c)* bytes holds just these payloads. Assume byte alignment, no headers, immediate coalescing of adjacent free space, no relocation, no growth and no fallback.

**Proposition.** For the two placements below, a contiguous request of *b* bytes fits the grouped layout and fails in arrival order exactly when *t* < *b* ≤ *nt*.

**Proof.** In arrival order, give each group two consecutive regions, temporary first. At validation every free interval has length *t* and a live block of length *c* separates adjacent holes. Instead reserve one contiguous region per retirement class and place the same payloads in them as they arrive. Releasing the temporary region yields one interval of length *nt*. Both layouts release exactly *nt* bytes on time. Comparing the two maxima gives the claim.

With decimal units and 125 groups of 8 MB temporary and 1 MB retained data, both layouts peak at 1,125 MB and free 1,000 MB. Only the second admits 10 MB. Equally, placing the 125 temporary regions side by side would yield the same span after coalescing. The reduction in owner count alone cannot explain the gain.

<!-- page -->

## Scope of the results

The partition theorem concerns a fixed population and a fixed representation. A program that learns a result’s lifetime before allocating it can choose a different partition. A program that can copy a result, replace an edge with a key or recycle an individual slot changes the constraints. The byte-seconds bound omits allocation headers, reserved capacity and the cost of maintaining additional regions.

The borrow argument uses the owner and access rules of CoD [5]. It establishes one interface obligation under those rules. It leaves the soundness of a complete implementation and the safety of destructive reuse through arbitrary aliases open.

## Conclusion

The coarsest exact ownership boundary groups objects whose retirement events coincide in every allowed execution. A required same-owner path across that boundary forces a delay. The latest event in each connected component gives both a lower bound on the delay and a schedule attaining it.

This explains why an interface can borrow individual cells while a single owner governs an entire cyclic graph. It also separates two costs. The retirement schedule determines which payloads must remain live. Address placement determines whether the next contiguous request fits. The effect of either choice on a running service requires workload and allocator measurements.

## References

[1] Mads Tofte and Jean-Pierre Talpin. [Region-Based Memory Management](https://www.sciencedirect.com/science/article/pii/S0890540196926139). *Information and Computation* 132(2), 109–176, 1997. [doi:10.1006/inco.1996.2613](https://doi.org/10.1006/inco.1996.2613).

[2] Karl Crary, David Walker and Greg Morrisett. [Typed Memory Management in a Calculus of Capabilities](https://www.cs.cornell.edu/talc/papers/capabilities.pdf). *ACM Symposium on Principles of Programming Languages*, 262–275, 1999. [doi:10.1145/292540.292564](https://doi.org/10.1145/292540.292564).

[3] Dan Grossman, Greg Morrisett, Trevor Jim, Michael Hicks, Yanling Wang and James Cheney. [Region-Based Memory Management in Cyclone](https://web.eecs.umich.edu/~bchandra/courses/papers/Grossman_Cyclone.pdf). *ACM SIGPLAN Conference on Programming Language Design and Implementation*, 282–293, 2002.

[4] Emery D. Berger, Benjamin G. Zorn and Kathryn S. McKinley. [Reconsidering Custom Memory Allocation](https://doi.org/10.1145/582419.582421). *ACM SIGPLAN Conference on Object-Oriented Programming, Systems, Languages, and Applications*, 2002. doi:10.1145/582419.582421.

[5] EvtWorks. [CoD language specification, v0.8.3](https://github.com/e-wrks/cod-lang/tree/v0.8.3/spec). [Binding and access](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Storage.md#binding-access-and-placement), [ownership transfer](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Storage.md#payload-transfer-and-place-selection) and [graph layout](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Regions.md#graph-edges-and-backing-movement).

### Use of generative AI

OpenAI Codex assisted with the literature search, drafting and revising the arguments and proofs, checking examples, and typesetting.

<!-- repository navigation -->

<a id="coarse-grained-ownership-and-fine-grained-reuse"></a>
<a id="what-survives-a-level-change"></a>
<a id="when-a-resource-outlives-its-container"></a>
<a id="mixing-32-bit-and-64-bit-links-in-one-program"></a>
<a id="whole-graph-relocation"></a>
<a id="what-a-future-checker-and-editor-should-explain"></a>

**Companion guide.** [Managing Memory with Regions in CoD](../docs/ManagingMemory.md) covers [returning a reference](../docs/ManagingMemory.md#which-owner-supports-the-returned-reference), [replacement](../docs/ManagingMemory.md#replace-a-revision-without-saving-a-stale-loan), [reuse](../docs/ManagingMemory.md#coarse-grained-ownership-and-fine-grained-reuse), [level changes](../docs/ManagingMemory.md#what-survives-a-level-change), [resource ownership](../docs/ManagingMemory.md#when-a-resource-outlives-its-container), [link widths](../docs/ManagingMemory.md#mixing-32-bit-and-64-bit-links-in-one-program) and [relocation](../docs/ManagingMemory.md#whole-graph-relocation).
