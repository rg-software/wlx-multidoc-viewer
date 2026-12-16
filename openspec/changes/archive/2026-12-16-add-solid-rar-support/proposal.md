# Proposal

## Why

libarchive's RAR4 reader rejects solid streams with
`RAR solid archive support unavailable`, so old solid RAR comic archives
(such as `Mad Comics 001.cbr`, 36 JPEGs) cannot be opened. After
`fix-comic-archive-fatal-errors` they are honestly declined, but users still
need them readable. libarchive supports RAR5 solid archives but cannot decode
this RAR4 solid class.

## What Changes

- Add a vendored **(lib)unarr** backend (`third_party/unarr`, LGPLv3, version
  1.2.0) for RAR4 archives on both platforms. unarr supports RAR4 solid
  compression and PPMd, which libarchive lacks.
- Keep libarchive for RAR5 (`Rar!\x1a\x07\x01\x00`), ZIP/CBZ, and 7-Zip/CB7;
  select the RAR4 backend by file signature/content in `ComicEngine`.
- Handle solid-RAR sequential compression for page dimension probing and
  extraction; enumeration failures and unsupported/corrupt RAR variants stay
  fail-closed.
- Add small solid/non-solid RAR4 regression fixtures, a Unicode-path test,
  and harness coverage; update docs/specs and LGPLv3 attribution/notices.
- Non-goals: creating RAR archives, password entry/encrypted headers,
  multi-volume CBR sets, and changing CBZ/CB7/RAR5 extraction.

## Capabilities

### Modified Capabilities

- `comic-archive-support`: adds solid RAR4 archive support with complete page
  enumeration/rendering while preserving corrupt archive rejection.

## Impact

- New vendored source/build: `third_party/unarr/` (common + RAR4 + Ppmd7
  subset; `COPYING`, `AUTHORS`, `VENDORED.md`) built as `wlx-unarr`.
- `src/rararchive.{h,cpp}` wrapper and `ComicEngine` RAR4 routing;
  shared comic image decode layer reused as-is.
- `tests/`, `examples/`, `tools/` - solid/non-solid RAR4 fixtures and
  `harness-solid-rar`; `AGENTS.md`, README, and license/notice updates.
- Both Windows and Linux; Windows uses unarr's wide-path open for Unicode
  archive paths (the reported path contains Cyrillic directory names).
  LGPLv3 compliance requires shipping the license/notices and a relinkable
  form (or the corresponding source/object files) for the statically linked
  unarr library.
