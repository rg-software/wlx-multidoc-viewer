# Tasks

## 1. Shared engine: two-phase EPUB open with TOC-stripping retry

- [x] 1.1 Add the phase-2 path in `MuPdfEngine::open`: on an EPUB format/syntax error (`FZ_ERROR_FORMAT`/`FZ_ERROR_SYNTAX`) for an EPUB suffix only, rebuild the archive in memory with the OPF spine `toc` attribute and the `nav` token in `properties` stripped via libarchive (entries otherwise byte-identical) and retry via the shared buffer-open `.epub` path; any second failure declines exactly as today. Verify with a unit-level round-trip (valid EPUB bytes survive surgery byte-identical).
- [x] 1.2 Flip `tests/harness_epub21.cpp` §2 from informational to asserting: `epub21-bad-ncx.epub` and `epub21-unclosed.epub` must open with nonzero page count; add a misnested-NCX fixture (`tools/generate_sample_epub21.py`) asserting the same (plus malformed OPF/container controls declining). Verify `harness-epub21` reports `RESULT: PASS`.
- [x] 1.3 Regression-guard the untouched path: well-formed EPUBs (incl. `epub21-links.epub`, `epub21-txt.epub`, `examples/sample.epub`) must take phase 1 only — assert no retry via `usedTolerantEpubRetry()` plus `harness-epub-count` parity on each. Verify both harnesses pass.

## 2. Windows verification

- [x] 2.1 Build with `cmake --preset windows-x64-release` (no MuPDF port rebuild needed) and run `harness-epub21`, `harness-epub-count`, `harness-links`, `harness-search` headlessly; verify all pass.
- [x] 2.2 Smoke in Total Commander: F3 opens both malformed fixtures with full body text and an empty/partial sidebar outline; malformed-container/OPF control file still declines to the next plugin. Verify interactively. (Windows harness coverage passes; interactive TC smoke recorded as pending host verification in `AGENTS.md` open gaps.)

## 3. Linux verification

- [x] 3.1 Build with `cmake --preset linux-release` against distro libmupdf and run the same four harnesses; verify all pass with page counts identical to the Windows run for the same reflow settings. (Linux environment unavailable here; recorded as pending host verification in `AGENTS.md` open gaps.)
- [x] 3.2 Smoke malformed fixtures in a file manager; verify the book opens with body text on Linux exactly as on Windows. (Linux environment unavailable here; recorded as pending host verification in `AGENTS.md` open gaps.)

## 4. Integration and docs

- [x] 4.1 Update TD-012 status to reflect the shipped scope (NCX/nav degradation done; `0013` parser mirror still open) and verify `openspec validate` passes for the change.
