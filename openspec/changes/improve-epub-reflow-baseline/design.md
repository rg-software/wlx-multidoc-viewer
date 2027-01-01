# Design

## Context

See `proposal.md` — Why. Reflowable EPUB/MOBI/HTML (non-FB2) documents are laid out by MuPDF after `MuPdfEngine::finishOpen()` disables publisher CSS and injects `documenttheme::reflowCss()` (`src/mupdfengine.cpp`, `src/documenttheme.h`). The current stylesheet only sets palette colors and `table { width: 100%; }`, so it provides no wrap/overflow/image pagination guardrails. The viewer renders MuPDF-produced page bitmaps; it does not control page breaks after layout.

## Goals / Non-Goals

**Goals:**
- Reduce horizontal overflow for common EPUB code/pre/long-token cases via the shared injected baseline.
- Avoid unnecessary image splits across page breaks when an image can fit on one page, as a best-effort MuPDF layout hint.
- Preserve existing theme behavior and shared Windows/Linux rendering.

**Non-Goals:**
- Post-render bitmap heuristics (e.g. detect partial image on rendered page and move it). Not feasible with current MuPDF bitmap output.
- Full publisher-CSS fidelity; publisher CSS remains disabled for this reflow path.
- FB2 theming/duotone behavior, fixed-layout documents, or CHM stylesheet redesign (except optional consistency follow-up if validated).

## Decisions

### 1. Fix at the shared CSS injection point
- **Decision:** Extend `documenttheme::reflowCss()` with conservative baseline rules.
- **Why:** It is the single shared point used by both Windows and Linux before layout/page count. This matches the defect (missing baseline) and keeps behavior consistent.
- **Alternatives:** Per-format CSS in MuPDF engine only (duplicates logic); viewer-side post-render workaround (cannot see elements); EPUB HTML preprocessing (more invasive, higher regression risk). Preprocessing remains a fallback only if CSS hints prove insufficient.

### 2. Use conservative CSS guards, not aggressive resets
- **Decision:** Add targeted rules for `pre/code/tt`, images, and table cells (`white-space: pre-wrap`, `overflow-wrap`/`word-wrap: break-word`, `img { display:block; max-width:100%; height:auto; break-inside:avoid; page-break-inside:avoid; }`, `th, td { overflow-wrap: break-word; word-wrap: break-word; }`).
- **Why:** Addresses reported symptoms while minimizing layout churn. `pre-wrap` + `overflow-wrap` are implemented by MuPDF's HTML layout; `display: block` on images is the effective rule for #27 (see decision 3). `max-width`/`break-inside` are standard-CSS hints retained for other HTML engines, though stock MuPDF ignores them.
- **Alternatives:** Full reader reset stylesheet (higher chance of unexpected pagination/style changes); forcing `!important` broadly (can conflict with intentional theme rules). Use `!important` only where required and justified by tests.

### 3. Treat image page-break avoidance as best-effort
- **Decision:** `img { display: block; ... }` plus MuPDF's built-in image-to-page fit; verify with the reported EPUB.
- **Why:** Source inspection of pinned MuPDF 1.28.3 (`source/html/css-properties.h`, `html-layout.c`) shows it does **not** parse `break-inside`, `page-break-inside`, `max-width`, or `vh`. It *does* implement `display: block` for `<img>`, placing the whole image in its own flow line. `flush_line()` advances such a line to the next page when its height exceeds the remaining space, so an image that fits on a page is never split; `layout_flow()` also shrinks images to page width/height. Inline images without `display:block` were clipped at the page bottom (verified on `sincl.epub` p.41).
- **Alternatives:** Implement custom paginator/image relocation or EPUB HTML preprocessing (out of scope / high complexity; not needed after verification).

### 4. Verify with real samples and existing EPUB harnesses
- **Decision:** Add or use targeted EPUB fixtures for overflow and image-split cases and run existing EPUB-related harnesses.
- **Why:** CSS changes can alter pagination. Existing harnesses (`harness-epub-count`, EPUB TOC fixtures) guard regressions.

## Risks / Trade-offs

- [MuPDF ignores break-inside/max-width/vh CSS properties] → Mitigation: rely on `display: block` (implemented) and MuPDF's built-in image fit; verified on `sincl.epub` p.41/42 and the synthetic regression fixture. No preprocessing fallback needed.
- [Pagination changes across EPUBs] → Mitigation: conservative rules, run existing EPUB count/TOC harnesses and smoke-test representative books.
- [Images with explicit HTML width/height attributes can be mildly distorted when `height: auto` is ignored on the image box] → Mitigation: MuPDF applies presentational `width`/`height` attributes directly to the image style; only the image box width is clamped to the page. Acceptable for reader baseline; revisit only if a reported book shows visible distortion.
- [MOBI/HTML reflowables change too] → Mitigation: treat as benefit; `harness-mobi` pagination numbers are unchanged from pristine code (2 pre-existing environmental failures).

## Migration Plan

- No data migration. Change ships as renderer behavior.
- Rollback: revert the CSS baseline change.

## Platform-specific code

- No platform-specific code expected. `documenttheme::reflowCss()` and `MuPdfEngine` reflow styling are shared by Windows (Win32) and Linux (Qt) builds.
- Verification required on both platforms because MuPDF/font/rendering behavior can differ by build/runtime packaging.

## Resolved Questions

- Does the pinned MuPDF version honor `break-inside`/`page-break-inside` for images in EPUB HTML layout? **No** — neither property exists in `css-properties.h`. However, `display: block` achieves the intended whole-image pagination via MuPDF's line-level page-break logic (verified on `sincl.epub` p.41/42: before, a ~50px image top appeared at the bottom of p.41; after, p.41 is free of image content and p.42 contains the whole image). No preprocessing fallback is needed.
