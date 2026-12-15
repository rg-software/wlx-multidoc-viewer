# Design

## Context

See `proposal.md` - Why. `ComicEngine::open()` (`src/comicengine.cpp`)
currently loops `while (archive_read_next_header(ar, &entry) == ARCHIVE_OK)`,
appends image entries, and then sets `m_valid = true` unconditionally
(`const bool readable = true; // header walk completed without fatal error`).
libarchive returns `ARCHIVE_OK` for a normal header, `ARCHIVE_WARN` for a
recoverable problem, `ARCHIVE_EOF` at the end, and `ARCHIVE_FAILED` /
`ARCHIVE_FATAL` for an unrecoverable problem. The RAR4 reader returns
`ARCHIVE_FATAL` with `RAR solid archive support unavailable` when it sees a
file header with `FHD_SOLID`; enumeration stops after entry 1 and the viewer
shows one page.

## Goals / Non-Goals

**Goals:**
- Open fails cleanly for any archive whose header walk ends in a fatal or
  failed read, regardless of how many entries were already seen.
- Recoverable warnings do not silently truncate enumeration.
- Error logging includes libarchive's `archive_error_string()`.

**Non-Goals:**
- Decoding RAR4 solid archives (separate `add-solid-rar-support` change).
- Changing page extraction/render behavior once `open()` succeeds.
- Surfacing a user-visible error dialog (the WLX contract only has
  open-success or no-document).

## Decisions

### D1: Fail closed on the whole archive

`open()` tracks the final `archive_read_next_header()` result:
- `ARCHIVE_OK` / `ARCHIVE_WARN`: process the entry; on `ARCHIVE_WARN` log a
  warning and continue the walk.
- `ARCHIVE_EOF`: enumeration completed normally.
- anything below `ARCHIVE_WARN` (i.e. `ARCHIVE_FAILED` / `ARCHIVE_FATAL`):
  log `archive_error_string()`, free the archive, clear `m_pages` and
  `m_dimCache`, set `m_valid = false`, and return `false`.

Rejected alternative: keep the partial page list and show what was readable.
That is exactly the misleading one-page result reported by users; partial
comics also violate the existing "corrupt container shows no document"
contract. Once solid RAR extraction lands, the solid archive will open fully
instead of being declined, but this fail-closed rule stays as the safety net
for genuinely broken archives.

### D2: Close the archive pointer on every path

The probe handle is freed before returning whether the walk succeeds or
fails, matching the existing resource pattern. No archive handle is kept
across opens.

## Risks / Trade-offs

- **[Risk] Existing users may see previously "working" truncated comics
  disappear** - Mitigation: those files were already incomplete; the
  separate solid-RAR change restores full support for the common cause.
- **[Risk] A recoverable `ARCHIVE_WARN` on an entry might later fail during
  extraction** - Mitigation: extraction already returns empty bytes / null
  image for a failed entry; only enumeration errors gate opening.
- **[Risk] Error text missing for some libarchive failures** - Mitigation:
  log both `archive_errno(ar)` and `archive_error_string(ar)` guarded for
  null.

## Platform-Specific Code

None in behavior. Windows continues to open with
`archive_read_open_filename_w` for Unicode paths; Linux uses
`archive_read_open_filename` with UTF-8 paths. The fail-closed logic lives in
the shared `ComicEngine::open()`.

## Migration Plan

No data or config migration. Rollback is a revert of the `open()` error
handling; tests and documentation revert with it.
