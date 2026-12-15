# Proposal

## Why

`ComicEngine::open()` stops enumerating at the first non-`ARCHIVE_OK` result
and still marks the archive valid. Old RAR4 solid archives (for example
`Mad Comics 001.cbr`) make libarchive return `ARCHIVE_FATAL` after the first
entry (`RAR solid archive support unavailable`), so the viewer opens a
misleading one-page document instead of reporting an unusable archive.

## What Changes

- Treat a failed/truncated archive header walk as a failed open: clear the
  page list, return `false`, and log libarchive's error string.
- Distinguish clean `ARCHIVE_EOF` from `ARCHIVE_FAILED`/`ARCHIVE_FATAL`
  during enumeration; tolerate `ARCHIVE_WARN` entries by continuing so a
  recoverable warning does not turn into a truncated comic.
- Add a regression fixture/harness proving an archive that fails mid-walk is
  declined rather than shown with a partial page count.
- Actual solid-RAR extraction remains out of scope and is covered by the
  separate `add-solid-rar-support` change.

## Capabilities

### Modified Capabilities

- `comic-archive-support`: the open contract now requires complete header
  enumeration; a fatal read error anywhere in the walk declines the archive
  instead of opening a partial document.

## Impact

- `src/comicengine.cpp` - enumeration error handling in `open()`.
- `tests/`, `examples/` - corrupt/truncated archive fixture and harness
  coverage; `CMakeLists.txt` harness target.
- `AGENTS.md` - record the fail-closed behavior in the known issues/gaps.
- Shared engine behavior on Windows and Linux (only existing path-opening
  code differs per platform).
