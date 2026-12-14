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
