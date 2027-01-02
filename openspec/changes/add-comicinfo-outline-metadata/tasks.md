# Tasks

## 1. Shared ComicInfo parsing and mapping

- [x] 1.1 Add ComicInfo.xml detection/read during comic archive open (shared libarchive/unarr paths) and parse a conservative metadata/bookmark subset, and verify the project builds on Windows (`cmake --preset windows-x64-release && cmake --build --preset windows-release`).
- [x] 1.2 Map parsed bookmarks to `OutlineItem` page navigation and expose selected metadata fields through `ComicEngine` while keeping missing/malformed ComicInfo fail-soft, and verify with a focused harness/fixture that bookmark navigation targets correct pages and malformed ComicInfo does not block open.

## 2. Regression and format coverage

- [x] 2.1 Add or update comic archive fixtures covering ComicInfo present/absent/malformed cases and verify existing comic behavior (page count/order/render dimensions) remains unchanged for archives without ComicInfo.
- [x] 2.2 Run relevant existing comic harnesses/regressions (including solid RAR/CBR coverage where available) and verify no regressions in archive open or page enumeration.

## 3. Linux build verification

- [ ] 3.1 Build the shared change on Linux (`cmake --preset linux-release && cmake --build --preset linux-release`) and verify the new/updated comic harnesses pass or are documented as pending when the Linux host is unavailable.
