# Memory management in CoD

[Memory Management at the Right Granularity](papers/CoarseGrainedOwnership.md) follows an importer whose allocator has 1,000 MB free in 125 separate holes. Retiring workspace and catalog data at different times changes whether the next 10 MB request fits. The paper gives the allocation sequence, assumptions, and a counterexample in which grouping retains more memory.

The [reuse experiment](experiments/reuse/README.md) places independent allocators in one caller-owned backing. The [representation experiment](experiments/reuse/representation/README.md) follows manager metadata across relocation. Each documents the inputs and tools for its C model. The experiments have a different workload from the paper’s fixed-window calculation.

See [regional ownership](https://github.com/e-wrks/cod-lang/blob/main/design/RegionalOwnership.md) for the language rules.

For working papers, the abstract states the programming-language question, the proposed answer and what the paper shows. The conclusion states the guarantee or design choice that follows, its conditions, and what remains open.

Propose changes and record user decisions in this repository’s [issues](https://github.com/e-wrks/cod-mem-mgmt/issues) and [pull requests](https://github.com/e-wrks/cod-mem-mgmt/pulls).
