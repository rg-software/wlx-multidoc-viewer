# Tasks

## 1. Shared comic image layer

- [x] 1.1 Add `src/comicimage.{h,cpp}` defining the shared comic page extension roster (union of MuPDF's CBZ image formats plus ICO) and `isComicImageEntry()`, with header-only `probeComicImageSize(const QByteArray&)` and `decodeComicImage(const QByteArray&)`; add the source to the plugin and every harness target in `CMakeLists.txt` and verify the Windows build links
- [x] 1.2 Implement the decode chain: Qt `QImageReader` over `QBuffer` (auto-transform for EXIF orientation where supported) first, then MuPDF `fz_new_image_from_buffer`/`fz_get_pixmap_from_image` under the shared MuPDF lock for formats Qt cannot decode, converting to RGB888; verify with a harness/fixture covering PNG/JPEG/TIFF/PNM/JP2 entries and record the supported-format results in the harness output
- [x] 1.3 Implement `probeComicImageSize` without full pixel decode (Qt reader size or MuPDF header metadata) and verify its dimensions match `decodeComicImage` for each fixture format, including a JPEG with EXIF orientation and an odd-sized image

## 2. Unify `ComicEngine` across containers

- [x] 2.1 In `src/formatdispatcher.cpp`, route `cbz`, `cbr`, and `cb7` to `ComicEngine`; leave `zip`/`fb2z` on `Fb2ZipEngine` and update the dispatcher comments; verify `createEngine` returns `ComicEngine` for all three comic suffixes and `Fb2ZipEngine` for `.zip`
- [x] 2.2 Update `src/comicengine.{h,cpp}` to use `isComicImageEntry`/`decodeComicImage`, and populate `m_dimCache` during the open enumeration pass by reading a bounded header prefix per entry and calling `probeComicImageSize`, skipping the rest of the entry; fall back to the existing extraction path only when probe fails; verify `pageDimensions()` returns cached dimensions without calling render for normal fixtures
- [x] 2.3 Add a generator/fixtures and a cross-container harness (e.g. `tests/harness_comic_unify.cpp` + target in `CMakeLists.txt`) with identical PNG/JPEG/TIFF/PNM page sets packed as `.cbz`, `.cbr`, and `.cb7`: assert equal page counts, natural order, dimensions, and rendered pixel checks across all containers; verify a mixed archive's TIFF page still renders from both CBZ and CBR
- [x] 2.4 Verify the layout-probe performance behavior with a multi-page fixture (or instrumentation in the harness) that opening does not invoke full page decode; assert all `pageDimensions` match decoded dimensions; update `AGENTS.md` (routing/engines, dropped MuPDF-CBZ note) and the capability spec delta accordingly

## 3. Integration checks

- [x] 3.1 Build the plugin and all harnesses on Windows (x64; x86 if available) and run the new harness plus existing archive/comic harnesses (`harness-fb2zip`, comic smoke coverage) to confirm valid CBZ/CBR/CB7 behavior and no regression; fix any link/source-list omissions in harness targets
- [x] 3.2 Build/configure on Linux with the system Qt/MuPDF/libarchive packages if the environment is available and document the result in the change notes; confirm no platform-specific code was introduced beyond existing path opening. (Linux environment unavailable here; recorded as pending host verification in `AGENTS.md` open gaps.)
