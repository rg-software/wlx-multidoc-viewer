# Tasks

## 1. Shared reflow CSS baseline

- [x] 1.1 Extend `documenttheme::reflowCss()` with conservative baseline rules for reflowable content (pre/code wrapping and long-token breaking, responsive images/tables, image block/avoid-break hints) while preserving existing palette and table-width behavior, and verify the change builds on Windows (`cmake --preset windows-x64-release && cmake --build --preset windows-release`).
- [x] 1.2 Add or update an EPUB layout regression fixture/harness that covers a long `<pre>`/unbreakable-token case (#29) and an image-near-page-break case (#27), and verify the harness passes with the new baseline (`tests/harness_epub_reflow.cpp`, `tools/generate_sample_epub_reflow.py`, `examples/epub-reflow-baseline.epub`; fails on the old CSS with both overflow and a clipped image, passes on the new baseline).

## 2. Regression verification

- [x] 2.1 Run existing EPUB regression harnesses (at minimum `harness-epub-count` and `harness-epub-toc`) and verify no pagination/TOC regressions from the CSS change. (`harness-epub-count`, `harness-epub-toc`, `harness-epub21`, `harness-cjkfallback`, `harness-document-theme`, `harness-reflow`, `harness-links`, `harness-search`, `harness-fb2zip`, `harness-icc` all pass; `harness-mobi` shows the 2 pre-existing environmental pagination failures, unchanged from pristine CSS.)
- [x] 2.2 Smoke-test the reported EPUB samples on Windows (`sincl.epub` page around 41/42 for image split, and a code-heavy EPUB for horizontal overflow) and record any MuPDF CSS limitation; if image break hints are not honored, capture the limitation as a follow-up note rather than expanding scope silently. (Confirmed: `sincl.epub` p.41 previously showed the top ~50px band of the image and p.42 started mid-image; with the baseline p.41 has no image content and p.42 shows the whole image. MuPDF ignores `break-inside`/`page-break-inside`/`max-width`/`vh`; `display: block` on `img` supplies the effective break behavior — recorded in `design.md`.)

## 3. Linux build verification

- [ ] 3.1 Build the shared change on Linux (`cmake --preset linux-release && cmake --build --preset linux-release`) and verify the affected EPUB fixtures/harnesses pass or are documented as pending when the Linux host is unavailable. (Pending: no Linux host in this environment; change is platform-agnostic CSS in `src/documenttheme.h`, and the new harness is Windows-only CMake target but uses only shared engine code.)
