# Tasks

## 1. Shared open-error handling

- [x] 1.1 In `src/comicengine.cpp`, change the `archive_read_next_header` probe loop to treat `ARCHIVE_OK`/`ARCHIVE_WARN` as continuing entries, `ARCHIVE_EOF` as normal completion, and `ARCHIVE_FAILED`/`ARCHIVE_FATAL` as open failure; free the archive on all paths and log `archive_error_string()`/`archive_errno()`
- [x] 1.2 On failed enumeration clear `m_pages`/`m_dimCache`, set `m_valid = false`, and return `false` from `ComicEngine::open()`; verify the reported `Mad Comics 001.cbr` no longer reports a 1-page document
- [x] 1.3 Add a regression harness (e.g. `tests/harness_comic_errors.cpp` + `harness-comic-errors` target in `CMakeLists.txt`) with a fixture that has a valid first entry followed by a failed/fatal header read (truncated archive or RAR4 solid fixture) asserting `createEngine(...)->open(path) == false` and `pageCount() == 0`; verify a normal sample archive still opens with its full page count

## 2. Documentation and integration

- [x] 2.1 Update `AGENTS.md` (known issues/gaps and comic-engine note) to record that incomplete archive enumeration declines the open; note the solid-RAR follow-up change
- [x] 2.2 Build the plugin and new harness on Windows and run `harness-comic-errors` plus the existing comic/archive coverage to confirm valid CBZ/CBR/CB7 behavior is unchanged
