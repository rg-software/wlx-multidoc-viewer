# Proposal

## Why

Issue #21: stock MuPDF aborts the whole EPUB open on a single malformed container/OPF/NCX tag (e.g. `<contentsrc="…"/>`), so books that SumatraPDF/sLister open are unreadable in our viewer on both Windows and Linux. recorded as TD-012.

## What Changes

- Malformed NCX/nav no longer kills the open: the book opens with spine content intact and an empty (or partial) outline.
- Malformed container/OPF still fails the open (the spine cannot be known without them).
- XML-level recovery mirrors SumatraPDF's `0013` patch (HTML-style mismatched-closer recovery) in our Windows overlay port.
- Linux (distro libmupdf, unpatchable) gets the same observable behavior via an engine-level fallback; no platform split in the open contract.

## Capabilities

### New Capabilities

- `epub-format`: durable EPUB open contract — spine-driven open, NCX/nav degradation policy, and XML recovery behavior shared by both platforms.

### Modified Capabilities

(none — `viewer-rendering` only constrains already-loaded documents; the open contract is new ground, and no `epub-format` spec exists yet.)

## Impact

- `overlay-ports/libmupdf` (patch file + `vcpkg_apply_patches` plumbing; Windows-only build effect, VS dev env + `VCPKG_ROOT` rebuild).
- `src/mupdfengine.*` (engine-level NCX fallback used everywhere, incl. Linux).
- `tests/harness_epub21.cpp` §2 flips from informational to asserting; fixtures `examples/epub21-{bad-ncx,unclosed}.epub` already exist.
