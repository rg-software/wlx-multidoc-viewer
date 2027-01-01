# Proposal

## Why

EPUB reflow in the viewer disables publisher CSS and injects only a minimal stylesheet (`documenttheme::reflowCss()`), so the MuPDF HTML pipeline has no baseline guards for common ebook content. This causes two user-visible failures on both Windows and Linux: long `<pre>`/code/URL tokens overflow horizontally (#29), and images can be split across a page break even when they would fit on one page (#27, e.g. `sincl.epub` p.41/42).

## What Changes

- Extend the shared reflow CSS baseline used by MuPDF-themed reflowables (EPUB/MOBI/HTML, non-FB2) with conservative layout-safety rules: wrapped/preformatted code blocks, long-token breaking, responsive images/tables, and image page-break avoidance.
- Keep existing palette/theming behavior (document bg/text colors, table width rule) intact.
- Treat #27 as a best-effort layout-hint fix in MuPDF's pagination (not a post-render bitmap heuristic), because pagination is owned by MuPDF during layout.
- Validate with reported EPUB cases and existing harnesses; no change to fixed-layout documents, FB2 duotone theming, or CHM's separate stylesheet unless needed for consistency.

## Capabilities

### New Capabilities

<!-- None. -->

### Modified Capabilities
- `epub-format`: Add reflow layout-safety requirements so EPUB body content does not overflow horizontally and images avoid unnecessary page-break splits when they can fit on a page.

## Impact

- Affected code: `src/documenttheme.h` (`reflowCss()`), shared MuPDF reflow path in `src/mupdfengine.cpp` (applies stylesheet before layout/count); possible test fixtures/harnesses for EPUB layout.
- Affected formats: EPUB directly; MOBI/HTML reflowables share the same injected baseline and may benefit. FB2 and fixed-layout formats are unaffected.
- Platforms: both Windows (Win32) and Linux (Qt) through the shared engine/CSS path.
- Risk: MuPDF CSS support is partial; rules must be conservative to avoid pagination regressions.
