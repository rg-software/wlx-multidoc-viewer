# Proposal

## Why

libarchive's RAR4 reader rejects solid streams with
`RAR solid archive support unavailable`, so old solid RAR comic archives
(such as `Mad Comics 001.cbr`, 36 JPEGs) cannot be opened. After
`fix-comic-archive-fatal-errors` they are honestly declined, but users still
need them readable; libarchive cannot decode this format.

## What Changes

- Add a vendored RARLAB UnRAR extraction backend (source + license) built into
  the plugin on both platforms; it supports RAR4 and RAR5 solid and
  non-solid archives.
- Make comic archive access pluggable: select the UnRAR backend for RAR
  containers and keep libarchive for ZIP/7z (CBZ/CB7). Page enumeration,
  natural ordering, shared image decoding, zoom/DPI/rotation, and dimensions
  remain in `ComicEngine`.
- Handle solid-archive sequential extraction semantics for page extraction
  and header probing; missing/corrupt/encrypted/multi-volume failures stay
  fail-closed.
- Add solid RAR regression fixtures (including Unicode path coverage) and
  harness tests; update docs/specs and licensing notices.
- Non-goals: creating RAR archives, password entry/encrypted headers,
  multi-volume CBR sets, changing CBZ/CB7 extraction.

## Capabilities

### Modified Capabilities

- `comic-archive-support`: adds support for opening solid RAR comic archives
  with complete page enumeration and rendering while preserving corrupt
  archive rejection.

## Impact

- New vendored source/build: `third_party/unrar/` and CMake static library
  target; license/attribution documentation is required.
- `src/comicengine.{h,cpp}` and a new archive-backend abstraction; shared
  comic image decode layer from `unify-comic-archive-engine` reused as-is.
- `tests/`, `examples/`, `tools/` - solid RAR4 fixture and harness; `AGENTS.md`
  known-issues/spec updates; all plugin and harness targets link the new
  backend.
- Both Windows and Linux; Windows must preserve Unicode archive paths (the
  reported path contains Cyrillic directory names).
