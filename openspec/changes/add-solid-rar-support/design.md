# Design

## Context

See `proposal.md` - Why. `ComicEngine` currently enumerates/extracts entries
through libarchive. libarchive's `archive_read_support_format_rar.c` returns
`ARCHIVE_FATAL` ("RAR solid archive support unavailable") on a file header
with `FHD_SOLID`; RAR4 solid archives such as `Mad Comics 001.cbr` have the
main header `MHD_SOLID` flag and solid file headers after the first entry.
The earlier `add-comic-rar-support` design avoided UnRAR for licensing/static
linking reasons; this change intentionally re-evaluates that for real-world
RAR4 solid files. `fix-comic-archive-fatal-errors` makes the current failure
clean; `unify-comic-archive-engine` provides the shared image/decoder layer
this change consumes.

## Goals / Non-Goals

**Goals:**
- Read all entries of RAR4/RAR5 solid CBR archives on Windows and Linux,
  including Unicode paths, through one archive-backend abstraction.
- Keep libarchive for ZIP/CBZ and 7z/CB7; preserve page ordering/image
  decoding/viewer semantics.
- Fail cleanly on unsupported RAR variants (encrypted, multi-volume, corrupt).

**Non-Goals:**
- Password prompting/decryption, multi-volume archive joining, RAR creation.
- Replacing libarchive for CBZ/CB7 or changing the viewer UI.
- Making solid-RAR random page access fast without sequential decompression
  (documented limitation).

## Decisions

### D1: Vendor RARLAB UnRAR as the RAR backend

Vendor the official UnRAR source under `third_party/unrar/` with its license
text and build it as a static library in CMake; do not use the vcpkg `unrar`
port because it is Windows-only/non-static. UnRAR is used only for reading
and extracting RAR archives (license-compliant extraction use); include
attribution/license in distribution. Legal review/approval is an explicit
implementation gate before merging. Alternative considered: external
`unrar.exe`/7z subprocess (runtime dependency, process/security/portability
cost) - rejected.

### D2: Backend selection by archive content, not suffix

Introduce a small `ComicArchive` interface (enumerate entries, extract entry
bytes by name) with two implementations:
- libarchive backend for ZIP and 7z (current `ComicEngine` logic);
- UnRAR backend for RAR4/RAR5 archives.

`ComicEngine::open()` probes the file signature (RAR4 `Rar!\x1a\x07\x00`,
RAR5 `Rar!\x1a\x07\x01\x00`) or selects based on backend capability; RAR uses
UnRAR, ZIP/7z use libarchive. This also has the side benefit that a `.cbr`
that is actually a ZIP still opens through libarchive. Page extraction calls
the same shared image decode/dimension helpers as other containers.

### D3: Solid-RAR extraction semantics

UnRAR exposes sequential extraction with a callback and can enumerate
headers. For solid archives, extracting entry N requires decompressing
preceding entries; reopen/scan/extract from the beginning for a page render
(or reuse a shared sequential pass where possible). Header-only dimensions
are still probed through the shared helper using entry prefixes; if reaching
later entries requires sequential decompression, keep dimensions correct
rather than silently guessing. Viewer page caching bounds repeated renders;
record the unavoidable solid-random-access cost as a known limitation.
Page extraction must not return the partial-archive result: any extraction
failure yields a null/blank page with a warning, and enumeration failures
still decline the open.

### D4: Unicode paths and platform boundaries

The reported archive path contains Cyrillic directories. On Windows, route
the archive path through a wide/UTF-8-aware conversion expected by the
vendored UnRAR layer (or stage/open via a Unicode-safe mechanism if the
library's path API is ANSI-only), and test with a Cyrillic path. Linux passes
UTF-8 paths unchanged. Both platforms use the same callback/extraction logic
and shared image decode layer; no viewer changes.

## Risks / Trade-offs

- **[Risk] UnRAR license restrictions / redistribution compliance** -
  Mitigation: include license file, document extraction-only use, obtain
  maintainer/legal approval; if rejected, the change cannot ship and solid
  RAR remains cleanly declined.
- **[Risk] Solid archives can be slow for random-access page jumps** -
  Mitigation: sequential probing/extraction reuse where possible, viewer
  render cache, document limitation; common sequential navigation remains
  usable.
- **[Risk] Vendored C++ builds across MSVC x64/x86 and Linux GCC** -
  Mitigation: build UnRAR as a standalone static target with warnings
  isolated; run builds on both platforms.
- **[Risk] Corrupt/malicious RAR handling** - Mitigation: keep fail-closed
  enumeration, validate sizes, never extract to disk, rely on UnRAR's
  callbacks and error codes; fuzz/smoke corrupt fixtures.

## Platform-Specific Code

Windows: new vendored static UnRAR library linked into the plugin and
harnesses; path handling adapts the existing Unicode path requirement
(wide/UTF-8 conversion) for the UnRAR API; x64 and x86 builds verified.
Linux: same UnRAR sources compiled by Ninja/GCC and linked; UTF-8 paths
passed directly; no runtime unrar executable dependency. Shared
`ComicEngine`/archive backend code behaves identically across platforms.

## Migration Plan

No data/config migration. Rollback removes the UnRAR backend and restores
the libarchive-only path (solid RARs decline cleanly via the fatal-error
fix). Update `AGENTS.md`, build docs, and license notices with the change.

## Open Questions

- UnRAR license/vendoring approval by the maintainer (blocks implementation
  start, not the behavioral specs).
