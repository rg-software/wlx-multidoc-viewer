# Tasks

## 1. Vendored unarr backend and license gate

- [x] 1.1 Vendor unarr 1.2.0 under `third_party/unarr/` (common + RAR4 + Ppmd7 subset, `unarr.h`, `COPYING`, `AUTHORS`, `VENDORED.md`) and add the LGPLv3 notice/license documentation required for distribution
- [x] 1.2 Add a `wlx-unarr` CMake static-library target with warnings isolated suitable for Windows x64/x86 static-md and Linux GCC/Ninja; verify the plugin target links and builds
- [x] 1.3 Add a thin C++ wrapper `src/rararchive.{h,cpp}` exposing enumerate, prefix-read, and extract-entry-bytes operations with explicit errors and Windows wide-path/Linux UTF-8 path handling; verify it lists and extracts entries from non-solid and solid RAR4 fixtures

## 2. Comic archive backend abstraction and integration

- [x] 2.1 Integrate RAR4 routing in `src/comicengine.*`: use `RarArchive` when the file has the RAR4 signature and keep libarchive for RAR5/ZIP/7z; verify existing CBZ/CB7 and RAR5 behavior is unchanged and a `.cbr` that is actually a ZIP still opens via libarchive
- [x] 2.2 Wire solid-aware prefix probing/extraction for RAR4 into `ComicEngine`, reusing the shared comic image decode/header-probe layer; verify page count/order/render for solid RAR4 fixture and the reported `Mad Comics 001.cbr` path (including the Cyrillic directory) shows all pages (fixture + Unicode-path case pass; the live T:\ file is pending host verification because the drive was disconnected in this environment)
- [x] 2.3 Ensure failure paths remain fail-closed: unsupported/encrypted/multi-volume/corrupt RAR archives decline or render blank per existing contract; verify with fixture(s) and harness assertions (no partial-page open)

## 3. Fixtures, harness, and integration checks

- [x] 3.1 Add committed solid and non-solid RAR4 fixtures plus a generator/tool note under `tools/`; add a harness target (`harness-solid-rar`) asserting full page count, natural order, page-1/later-page render dimensions, Unicode-path opening, and no full pixel decodes during open/probing; run it on Windows
- [x] 3.2 Update `AGENTS.md` (known issues/gaps, engine/build notes, license), README build prerequisites/notices, and TD entries; verify docs accurately describe supported RAR variants and limitations
- [x] 3.3 Build plugin and harnesses on Windows x64/x86 (when available) and Linux if available, run existing comic/archive harnesses plus the new solid-RAR harness, and confirm full-build tests pass with no regression to CBZ/CB7/image decoding (Windows x64 Ninja static build: 260/260 targets built; harness-solid-rar, comic-unify, modern-images, comic-errors, fb2zip all pass; Linux and x86 builds unavailable here and recorded pending host verification)
