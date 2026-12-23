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

## Rendering mathematics in papers and documentation

- Aim for readable [GitHub Markdown](https://docs.github.com/en/get-started/writing-on-github/working-with-advanced-formatting/writing-mathematical-expressions)
  and a correct PDF from the same source. Use `$...$` for inline math and
  put each `$$` delimiter on its own line for display math. Leave a blank
  line before and after the display.
- Prefer notation both renderers support. For a named function followed by
  parentheses, `\mathrm{extract}(v,p)` avoids GitHub’s rejection of
  `\operatorname{extract}(v,p)`. Check the GitHub preview when possible,
  especially for new macros, multiline equations and formulas in lists.
  If a workaround changes the meaning or breaks the PDF, preserve the
  mathematics and report the GitHub limitation.
- **Correct PDF rendering is required.** When adding or changing mathematics
  or its layout, generate the PDF from the Markdown and visually inspect the
  affected pages, including page breaks. Check that every expression is
  complete and legible, with correct indices, alignment and line breaks.
  Fix raw TeX, missing glyphs, clipping and overlaps before handoff. A
  successful build or a clean GitHub preview alone cannot establish this.

## PDF appearance

Use only black, white and shades of gray throughout every PDF, including
links, figures, tables and code. Underline links and use labels, line styles
or patterns to distinguish data. Check the rendered pages for color and
legibility.
