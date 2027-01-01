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
- **Decision:** Add targeted rules for `pre/code/tt`, images, and tables/cells (`white-space: pre-wrap`, `overflow-wrap`/`word-wrap: break-word`, `img { display:block; max-width:100%; height:auto; break-inside:avoid; page-break-inside:avoid; }`, table/cell wrapping as needed).
- **Why:** Addresses reported symptoms while minimizing layout churn. `max-width:100%` and block images directly support #27/#29.
- **Alternatives:** Full reader reset stylesheet (higher chance of unexpected pagination/style changes); forcing `!important` broadly (can conflict with intentional theme rules). Use `!important` only where required and justified by tests.

### 3. Treat image page-break avoidance as best-effort
- **Decision:** Rely on CSS break hints and sizing constraints; verify with the reported EPUB.
- **Why:** MuPDF owns pagination. Break properties may be partially supported; sizing constraints still improve fit.
- **Alternatives:** Implement custom paginator/image relocation (out of scope / high complexity).

### 4. Verify with real samples and existing EPUB harnesses
- **Decision:** Add or use targeted EPUB fixtures for overflow and image-split cases and run existing EPUB-related harnesses.
- **Why:** CSS changes can alter pagination. Existing harnesses (`harness-epub-count`, EPUB TOC fixtures) guard regressions.

## Risks / Trade-offs

- [MuPDF ignores some CSS properties] → Mitigation: keep rules simple, verify on reported samples; if break hints fail, evaluate limited preprocessing fallback in a follow-up.
- [Pagination changes across EPUBs] → Mitigation: conservative rules, run existing EPUB count/TOC harnesses and smoke-test representative books.
- [Large images still split when taller than a page] → Mitigation: accept split only for oversized images; keep width/height constraints to avoid horizontal overflow.
- [MOBI/HTML reflowables change too] → Mitigation: treat as benefit, smoke-test at least one non-EPUB reflowable if available.

## Migration Plan

- No data migration. Change ships as renderer behavior.
- Rollback: revert the CSS baseline change.

## Platform-specific code

- No platform-specific code expected. `documenttheme::reflowCss()` and `MuPdfEngine` reflow styling are shared by Windows (Win32) and Linux (Qt) builds.
- Verification required on both platforms because MuPDF/font/rendering behavior can differ by build/runtime packaging.

## Open Questions

- Does the pinned MuPDF version honor `break-inside`/`page-break-inside` for images in EPUB HTML layout? If not, a follow-up preprocessing fallback may be needed for #27.
