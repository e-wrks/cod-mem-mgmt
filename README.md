# Memory management in CoD

[Managing Memory with Regions in CoD](docs/ManagingMemory.md) is the practical guide. Start with a [runnable fare example](docs/examples/Fare.cod), decide [what an audit must keep](docs/ManagingMemory.md#which-owner-should-carry-an-audit-result), then check [replacement and transfer](docs/ManagingMemory.md#owner-identity-target-identity-and-representation), [reuse](docs/ManagingMemory.md#coarse-grained-ownership-and-fine-grained-reuse) and [image layout](docs/ManagingMemory.md#link-width-and-relocation). The [service evaluation guide](docs/ManagingMemory.md#how-to-evaluate-a-long-running-service) distinguishes retained payload, free spans and process footprint.

[Memory Management at the Right Granularity — Coarse-Grained Ownership Tracking](papers/CoarseGrainedOwnership.md) derives the minimum number of regions for exact retirement under a fixed grouping. It proves a lower bound on excess retention when stored links force objects together and shows why exact retirement alone cannot guarantee a contiguous allocation.

The language reference is [CoD v0.8.3](https://github.com/e-wrks/cod-lang/blob/v0.8.3/spec/Regions.md#graph-edges-and-backing-movement). The guide labels compiler observations and production plans separately.

The [reuse experiment](experiments/reuse/README.md) places independent managers in **one** caller-owned backing. The [representation experiment](experiments/reuse/representation/README.md) follows their metadata across relocation. Both are C models. Their measurements describe those models separately from the paper's fixed-window calculation and the production plan.

See the [arXiv preflight checklist](docs/ArxivPreflight.md) for manuscript review, PDF verification and submission preparation. The [r2 reproduction instructions](docs/ArxivPreflight.md#reproduce-r2-locally) cover the grayscale PDF and [finite model check](experiments/retirement/check_model.py).

Propose changes and record user decisions in this repository’s [issues](https://github.com/e-wrks/cod-mem-mgmt/issues) and [pull requests](https://github.com/e-wrks/cod-mem-mgmt/pulls).
