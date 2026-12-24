# Preparing a memory management paper for arXiv

A GitHub release makes a revision available for reading and reproduction. An arXiv submission is a separate decision. During preparation, work locally and check the current [submission guidelines](https://info.arxiv.org/help/submit/index.html). Publishing a release gives no permission to start an arXiv submission, upload files, accept terms or choose a license.

## Check the scholarship and authorship

- [ ] State the research question, assumptions, contribution and limits. Compare the claim with prior work. Check each proof against its quantifiers and counterexamples. Put API walkthroughs and operational advice in the [product guide](ManagingMemory.md). Keep the reasoning needed to evaluate the result in the paper.
- [ ] Verify every citation against the work it describes. Include enough bibliographic information to identify the source in print. Test public links to code and data without relying on local files or private access. Link revision-specific observations to a public revision and distinguish measurements, calculations and plans. See [format requirements](https://info.arxiv.org/help/policies/format_requirements.html).
- [ ] Confirm the title, full human byline, ordering and any supplied affiliations with the authors. Check the first page and PDF properties. Obtain all authors’ consent before submission. The [metadata rules](https://info.arxiv.org/help/prep.html) cover names and collaborations.
- [ ] Describe significant use of generative AI in the paper, including what it helped produce. Each human author remains responsible for the text, proofs, results and references. Tools do not qualify for authorship. See [arXiv’s moderation policy](https://info.arxiv.org/help/moderation/index.html).

## Choose the submission format from the source

| How the manuscript was produced | What to prepare |
| --- | --- |
| Markdown rendered directly to PDF with ReportLab, as in r2 | Follow the [PDF route](https://info.arxiv.org/help/submit_pdf.html). Put the complete article and figures in one machine-readable PDF. Keep the guide, repository, source archive, checksums and metadata notes outside the upload directory. |
| TeX or LaTeX, including a Markdown pipeline that uses TeX | Prepare the [complete TeX sources](https://info.arxiv.org/help/submit_tex.html) with the files required to build the paper. A local PDF is useful for proofing. See [why arXiv requests TeX](https://info.arxiv.org/help/faq/whytex.html). |

Check the actual build path before reusing a previous release procedure. If ancillary material is needed, consult the [ancillary file rules](https://info.arxiv.org/help/ancillary_files.html) separately. A GitHub source ZIP bundles material for readers.

## Inspect the PDF

Follow [arXiv’s format requirements](https://info.arxiv.org/help/policies/format_requirements.html) and [PDF guidance](https://info.arxiv.org/help/submit_pdf.html).

- [ ] Use single spacing, 10–14 point type and margins of at least one inch (25.4 mm). Inspect small print in tables, code, notes and references. Include title, authors and complete references.
- [ ] Remove review comments, highlighted passages, marginal annotations, line numbers, advertising and obstructive watermarks. Keep slides and posters out of the article. Check that any copyright notice permits the distribution being granted.
- [ ] Embed all fonts as outlines. Avoid bitmap fonts, scans, password protection, JavaScript and interactive media. Check that text can be searched and copied in reading order, including mathematical signs and author names.

### Additional checks for this repository

- [ ] Use black, white and gray throughout, including links, code, figures and table fills. Underline links. Use labels and line styles where color would otherwise carry meaning. Keep page furniture inside the same one-inch boundary.
- [ ] Keep GitHub Markdown legible. Prefer short expressions, simple tables and standard math syntax. Check the actual GitHub view for blocked macros, broken anchors and stray delimiters. Replace fragile notation with an equivalent readable expression when possible. The PDF must preserve the full argument and notation.
- [ ] Render every page and inspect it at reading size. Look for clipped columns, missing glyphs, collisions with page numbers and awkward page breaks. Compare text extraction with the source, especially inequalities, minus signs and owner names. Check that links open the cited targets. A thumbnail or text extraction alone can miss rendering errors.
- [ ] Rebuild from the exact revision being released. Keep binaries out of Git. Publish the PDF and supporting materials as versioned GitHub assets, verify their digests after upload and preserve earlier releases.

## Reproduce r2 locally

Extract the **companion ZIP** from [r2](https://github.com/e-wrks/cod-mem-mgmt/releases/tag/r2) and run these commands at its root. The ZIP includes the small ReportLab renderer for this manuscript. Use Python 3, ReportLab 5.2.0 and the TrueType faces for Noto Serif, Noto Sans, Noto Sans Mono and Noto Sans Math. Set `NOTO_DIR` if they are outside `/usr/share/fonts/truetype/noto`.

```sh
python3 -m venv .venv
.venv/bin/python -m pip install reportlab==5.2.0
.venv/bin/python render.py CoarseGrainedOwnership-r2.pdf
.venv/bin/python experiments/retirement/check_model.py
```

The renderer uses the manuscript’s page breaks and omits repository navigation. Check the five pages after rebuilding. The [finite model check](../experiments/retirement/check_model.py) enumerates 5,832 small cases and replays the placement example. It supplements the proofs. For compiler results use the [fare exercise and its controls](ManagingMemory.md#which-owner-supports-the-returned-reference).

With Poppler installed, `pdfinfo` reports the page count, title, author and encryption status. Use `pdffonts` to check embedding, `pdftotext -layout` to inspect the extracted text and `pdftoppm -png -r 144` to render the pages. Inspect RGB renders before any conversion to grayscale so unexpected color remains visible.

## Prepare metadata locally

- [ ] Copy the final title and author names from the paper. Prepare ASCII text for the [metadata fields](https://info.arxiv.org/help/prep.html), using supported TeX forms for accents or math where needed. Replace typographic quotes and long dashes. Inspect the rendered result.
- [ ] Use the paper’s abstract without the heading. Stay within 1,920 characters and avoid dependence on numbered references. Check optional comments and page count against the released file. Supply a journal reference or DOI only when applicable to this work.
- [ ] Select the category by the primary research contribution. [cs.PL](https://arxiv.org/category_taxonomy#cs.PL) is a candidate for the ownership paper. Confirm the choice with the author. A GitHub revision number and an arXiv version are independent.

## Only when the author authorizes arXiv submission

- [ ] Confirm the registered submitting author, authority to submit, [endorsement](https://info.arxiv.org/help/endorsement.html) for the category and all necessary rights. Have the author review the [submittal agreement](https://info.arxiv.org/help/policies/submission_agreement.html) and select the [license](https://info.arxiv.org/help/license/index.html). The license for a posted version is irrevocable. A repository license does not determine this choice.
- [ ] Upload only the prepared submission files under the authorized scope. Compare arXiv’s processed preview and displayed metadata against the reviewed manuscript. Fix any discrepancies and repeat the checks before final submission. Local checks cannot establish acceptance.
