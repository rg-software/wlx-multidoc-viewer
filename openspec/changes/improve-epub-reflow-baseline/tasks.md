# Tasks

## 1. Shared reflow CSS baseline

- [ ] 1.1 Extend `documenttheme::reflowCss()` with conservative baseline rules for reflowable content (pre/code wrapping and long-token breaking, responsive images/tables, image block/avoid-break hints) while preserving existing palette and table-width behavior, and verify the change builds on Windows (`cmake --preset windows-x64-release && cmake --build --preset windows-release`).
- [ ] 1.2 Add or update an EPUB layout regression fixture/harness that covers a long `<pre>`/unbreakable-token case (#29) and an image-near-page-break case (#27), and verify the harness passes with the new baseline.

## 2. Regression verification

- [ ] 2.1 Run existing EPUB regression harnesses (at minimum `harness-epub-count` and `harness-epub-toc`) and verify no pagination/TOC regressions from the CSS change.
- [ ] 2.2 Smoke-test the reported EPUB samples on Windows (`sincl.epub` page around 41/42 for image split, and a code-heavy EPUB for horizontal overflow) and record any MuPDF CSS limitation; if image break hints are not honored, capture the limitation as a follow-up note rather than expanding scope silently.

## 3. Linux build verification

- [ ] 3.1 Build the shared change on Linux (`cmake --preset linux-release && cmake --build --preset linux-release`) and verify the affected EPUB fixtures/harnesses pass or are documented as pending when the Linux host is unavailable.
