# CoD research on memory management

## Preparing pull requests

- The CoD design mainline’s main chat and side chats use this repository’s
  local primary working tree by default to prepare and update pull requests.
  Coordinate branch switches across chats and preserve any work in progress.
  Check out the PR branch there, commit and push the changes, then return to
  `main` at handoff when safe. Use Git revision queries for read-only review.

## Framing papers and related discussions

Lead with the computer science question about CoD’s design. Use the business
example to motivate the question, test a claim or exhibit a counterexample.
The contribution should remain clear if the reader replaces the example
with another application.

- In the abstract, state the question, the mechanism or proposed answer and
  what the paper establishes.
- In the conclusion, state the result, its assumptions and limits, and what
  remains open. Distinguish a design proposal, an argument and an observation
  from a running implementation.
- In related issues and pull requests, name the design question or technical
  change in the title and opening paragraph. Explain which claim is at stake
  and what evidence would settle it. Keep application details with the
  motivating case, reproduction steps or verification results.

For example, distinguish what the owner proves about reference lifetime from
what an allocation policy can achieve for a particular workload. Label worked
allocation traces, measurements and hypotheses separately.

## Preparing papers and releases

- Keep the paper focused on the question, prior work, assumptions, derivations,
  proofs and limits. Put worked examples, diagnostics, detailed design choices
  and measurement advice in the [product guide](docs/ManagingMemory.md).
  Maintain incoming links when moving sections.
- Follow the [arXiv preflight checklist](docs/ArxivPreflight.md) and recheck
  the official guidance it links before preparing a submission. Verify the
  human byline, references, public evidence links, significant AI disclosure
  and title and abstract metadata. Keep author decisions explicit.
- Prefer portable GitHub Markdown and inspect the rendered math and tables.
  Correct PDF rendering is mandatory. Use grayscale only, embedded outline
  fonts, searchable text, single spacing, 10–14 point type and at least
  one inch of clear margin. Render and inspect every page, check text
  extraction and verify links and PDF properties.
- Keep release binaries outside Git. Build from the tagged source and check
  the uploaded GitHub assets against the local files. Keep review notes,
  examples and GitHub archives separate from arXiv upload files.
- GitHub publication does not authorize an arXiv upload or submission.
  Wait for explicit authorization for arXiv. Use the submission route
  appropriate to the actual build pipeline, confirm rights and license
  with the author and inspect arXiv’s processed preview before submitting.
