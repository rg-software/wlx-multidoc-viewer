# Tasks

## 1. Vendored UnRAR backend and license gate

- [ ] 1.1 Confirm maintainer approval of vendoring RARLAB UnRAR under `third_party/unrar/` with its license/attribution; record the decision and add the license file to the repository/distribution docs
- [ ] 1.2 Add the UnRAR source subset and a CMake static-library target (warnings isolated) suitable for Windows x64/x86 static-md and Linux GCC/Ninja; verify the plugin target links and builds on the available platforms
- [ ] 1.3 Add a thin C++ wrapper `src/rararchive.{h,cpp}` exposing enumerate and extract-entry-bytes operations with explicit error reporting, including wide/UTF-8 path handling on Windows; verify it can list and extract entries from a non-solid and a solid RAR fixture

## 2. Comic archive backend abstraction and integration

- [ ] 2.1 Introduce a `ComicArchive` backend abstraction in `src/comicengine.*` (or a new header), move the existing libarchive enumeration/extraction into a libarchive backend, and add the UnRAR backend chosen by RAR signature (with libarchive handling ZIP/7z); verify existing CBZ/CB7 behavior is unchanged and a `.cbr` that is actually a ZIP still opens via libarchive
- [ ] 2.2 Wire solid-aware extraction and dimension probing for the UnRAR backend into `ComicEngine`, reusing the shared comic image decode/header-probe layer from `unify-comic-archive-engine`; verify page count/order/render for a solid RAR4 fixture and the reported `Mad Comics 001.cbr` path (including the Cyrillic directory) shows all pages
- [ ] 2.3 Ensure failure paths remain fail-closed: unsupported/encrypted/multi-volume/corrupt RAR archives decline or render blank per existing contract; verify with fixture(s) and harness assertions (no partial-page open)

## 3. Fixtures, harness, and integration checks

- [ ] 3.1 Add a small committed solid RAR4 fixture (and a non-solid/Unicode-path test case) plus a generator/tool note under `tools/`; add a harness target in `CMakeLists.txt` asserting full page count, natural order, and page-1/later-page render dimensions for solid RAR, and run it on Windows
- [ ] 3.2 Update `AGENTS.md` (known issues/gaps, engine/build notes, license) and README/build prerequisites with the UnRAR dependency; verify docs accurately describe supported RAR variants and limitations
- [ ] 3.3 Build plugin and harnesses on Windows x64/x86 and Linux if available, run existing comic/archive harnesses plus the new solid-RAR harness, and confirm the full-build tests pass with no regression to CBZ/CB7/image decoding
