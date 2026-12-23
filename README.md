# Memory management in CoD

[Memory Management at the Right Granularity — Coarse-Grained Ownership Tracking](papers/CoarseGrainedOwnership.md) asks how a program can release a whole graph at once while checking access to individual fields. The railway importer shows how those choices affect the lifetime of a result and the space available to the next allocation. Its output buffer illustrates [when to reuse storage and when to release it independently](papers/CoarseGrainedOwnership.md#coarse-grained-ownership-and-fine-grained-reuse). The paper also examines [what survives a level change](papers/CoarseGrainedOwnership.md#what-survives-a-level-change), [32-bit and 64-bit links in one program](papers/CoarseGrainedOwnership.md#mixing-32-bit-and-64-bit-links-in-one-program) and [when a resource outlives its container](papers/CoarseGrainedOwnership.md#when-a-resource-outlives-its-container).

The reference is [CoD v0.8.0](https://github.com/e-wrks/cod-lang/blob/v0.8.0/spec/Regions.md#graph-edges-and-backing-movement). The [production plan for lexical resource collections](https://github.com/e-wrks/cod-lang/blob/930e1916d3daab008321770857a357c8f0985de6/design/ProductionWidgetOwnership.md#independent-backing-for-each-collection) gives each independently constructed collection its own backing. A borrowed view follows the lender's storage.

The [reuse experiment](experiments/reuse/README.md) places independent managers in **one** caller-owned backing. The [representation experiment](experiments/reuse/representation/README.md) follows their metadata across relocation. Both are C models. Their measurements describe those models separately from the paper's fixed-window calculation and the production plan.

For working papers, the abstract states the programming-language question, the proposed answer and what the paper shows. The conclusion states the guarantee or design choice that follows, its conditions, and what remains open.

Propose changes and record user decisions in this repository’s [issues](https://github.com/e-wrks/cod-mem-mgmt/issues) and [pull requests](https://github.com/e-wrks/cod-mem-mgmt/pulls).
