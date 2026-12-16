# Design

## Context

See `proposal.md` - Why. `ComicEngine` currently enumerates/extracts entries
through libarchive. libarchive's `archive_read_support_format_rar.c` returns
`ARCHIVE_FATAL` ("RAR solid archive support unavailable") on a file header
with `FHD_SOLID`; RAR4 solid archives such as `Mad Comics 001.cbr` have the
main header `MHD_SOLID` flag and solid file headers after the first entry.
libarchive's RAR5 reader supports solid RAR5 streams, but not this RAR4
class. `fix-comic-archive-fatal-errors` makes the current failure clean;
`unify-comic-archive-engine` provides the shared image/decoder layer this
change consumes.

The earlier draft proposed vendoring RARLAB UnRAR. After license review,
unarr (selmf/unarr) was chosen instead: it is LGPLv3 (OSI-approved), supports
RAR4 solid + PPMd, and avoids the non-OSI UnRAR restriction on recreating the
RAR compression algorithm or building a RAR-compatible archiver. The trade-off
is LGPLv3 static-linking compliance and RAR5 staying on libarchive.

## Goals / Non-Goals

**Goals:**
- Read all entries of RAR4 solid CBR archives (RAR5 remains libarchive) on
  Windows and Linux, including Unicode paths, through one backend abstraction.
- Preserve page ordering/image decoding/viewer semantics.
- Fail cleanly on unsupported RAR variants (encrypted, multi-volume, corrupt).

**Non-Goals:**
- Password prompting/decryption, multi-volume archive joining, RAR creation.
- Replacing libarchive for CBZ/CB7/RAR5 or changing the viewer UI.
- Making solid-RAR random page access fast without sequential decompression
  (documented limitation).

## Decisions

### D1: Vendor (lib)unarr as the RAR4 backend

Vendor unarr 1.2.0 (commit `834ed49f82a4a4eba5baab033b72e38d0538793c`) under
`third_party/unarr/` with `COPYING` (LGPLv3), `AUTHORS`, `VENDORED.md`, and
only the common stream/utility code + RAR4 decoder + Ppmd7 LZMA-SDK subset
needed by that decoder. Build it as the static `wlx-unarr` target; warnings
are isolated on the vendored target. Keep libarchive for RAR5, ZIP/CBZ, and
7z/CB7. Alternatives considered: RARLAB UnRAR (non-OSI source-available
license; permits read-only extraction with notice, but adds a proprietary-use
restriction), external `unrar.exe`/7z subprocess (runtime dependency/process
cost); rejected. LGPLv3 distribution must include notices and a relinkable
form (or source/object files) for the statically linked library.

### D2: Backend selection by archive content, not suffix

`RarArchive` checks the RAR4 signature (`Rar!\x1a\x07\x00`) and main-header
`MHD_SOLID` flag. `ComicEngine::open` tries that wrapper first; when it is not
RAR4 (RAR5/ZIP/7z) it keeps the existing libarchive path. RAR5 solid remains
libarchive's RAR5 reader; a `.cbr` that is actually a ZIP still opens through
libarchive. Page extraction calls the shared image decode/dimension helpers.

### D3: Solid-RAR streaming and dimension probing

unarr's archive API parses headers cheaply and offers `ar_parse_entry_at`
(offsets) plus sequential `ar_parse_entry`/`ar_entry_uncompress`. For a
non-solid RAR4, open reads a bounded prefix per image entry for header
dimensions without draining the rest. For a solid RAR4, open consumes every
entry in archive order (discarding non-images and the remainder after the
dimension prefix) so unarr's shared solid window stays valid; no image pixels
are decoded during probing. Rendering uses `readEntry` with full extraction;
sequential pages reuse unarr's solid state, while random jumps trigger unarr's
restart-from-start path (documented solid-random-access cost). Viewer page
caching bounds repeated renders. Extraction failures yield null/blank pages
with warnings; enumeration failures still decline the open.

### D4: Unicode paths and platform boundaries

On Windows, `RarArchive` uses unarr's `ar_open_file_w` with the UTF-16 path so
Cyrillic directory names work; Linux passes the encoded path via UTF-8
`ar_open_file`. Both platforms use the same wrapper, backend selection, and
shared image decode layer; no viewer changes.

## Risks / Trade-offs

- **[Risk] LGPLv3 static-linking compliance** - Mitigation: include COPYING,
  AUTHORS, VENDORED.md, README/license notice, and provide relinkable form or
  corresponding source/objects in distribution; if that is unacceptable,
  fall back to the separately-considered UnRAR notice-only option.
- **[Risk] unarr supports RAR4 only** - Mitigation: keep libarchive for
  RAR5/ZIP/7z; verify RAR5 solid still opens through libarchive in the
  regression harness where fixture availability allows.
- **[Risk] Solid archives can be slow for random-access page jumps** -
  Mitigation: sequential probing/extraction reuse, viewer render cache,
  documented limitation.
- **[Risk] Vendored C code builds across MSVC x64/x86 and Linux GCC** -
  Mitigation: build `wlx-unarr` as a standalone warning-isolated target; run
  both-platform builds where available.
- **[Risk] Corrupt/malicious RAR handling** - Mitigation: keep fail-closed
  enumeration, validate sizes, never extract to disk, rely on unarr error
  codes; fuzz/smoke corrupt fixtures.

## Platform-Specific Code

Windows: `wlx-unarr` static library linked into the plugin and harnesses;
`RarArchive` uses `ar_open_file_w` for Unicode paths; x64 (and x86 if the
toolchain is available) verified. Linux: same unarr sources compiled by
Ninja/GCC and linked; UTF-8 paths passed to `ar_open_file`. Shared
`ComicEngine`/`RarArchive` code behaves identically across platforms.

## Migration Plan

No data/config migration. Rollback removes the unarr backend/library and
restores the libarchive-only path (solid RAR4s decline cleanly via the
fatal-error fix). Update `AGENTS.md`, README prerequisites/notices, and
license documentation with the change.

## Open Questions

None - maintainer approved pursuing the LGPLv3 unarr route over UnRAR.
