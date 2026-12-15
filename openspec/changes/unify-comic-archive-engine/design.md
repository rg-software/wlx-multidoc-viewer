# Design

## Context

See `proposal.md` - Why. Today `isImageEntry()` accepts only
`png/jpg/jpeg/gif/bmp`, decoding via `QImage::fromData`, while MuPDF's CBZ
handler accepts its own `cbz_ext_list` (including TIFF, JP2, JBIG2, PNM, JXR)
and decodes with MuPDF's image pipeline. `ViewerController::computeLayout()`
queries `pageDimensions()` for every page; `ComicEngine::pageDimensions()`
currently gets dimensions by calling `renderPageLocked(page, 1.0f, 1.0f, 0)`,
which extracts and fully decodes every page at open. MuPDF's CBZ page bounds
come from image headers instead, which is why its layout probe is cheap.

## Goals / Non-Goals

**Goals:**
- One container layer for `.cbz`/`.cbr`/`.cb7` with identical page
  enumeration and image handling.
- Preserve every image format that MuPDF's CBZ path rendered before the
  switch, plus Qt-native formats, across all comic containers.
- Fast open/layout: page dimensions must not require full pixel decodes;
  no per-page full render during `computeLayout()`.

**Non-Goals:**
- Adding WebP/AVIF decoders (separate `add-webp-avif-image-support` change).
- Extracting solid RAR archives (separate `add-solid-rar-support` change).
- Changing the `.zip` FB2 probe (`Fb2ZipEngine`), adding `.cbt`, or changing
  viewer/controller layout math.
- Random-access acceleration of libarchive entry extraction; rendering still
  reopens the archive per page as CBR/CB7 already do, cached by the viewer.

## Decisions

### D1: Route `.cbz` through `ComicEngine`

`formatdispatcher.cpp` sends `cbz`, `cbr`, and `cb7` to `ComicEngine`.
`Fb2ZipEngine` keeps `zip`/`fb2z`; MuPDF remains the default document engine
for PDF/EPUB/XPS/MOBI/TIFF/etc. Alternatives considered: keep CBZ on MuPDF
and patch its image loader (platform-inconsistent because Linux uses system
MuPDF) or probe archive contents before choosing (two ordering/decoding
behaviors for the same extension). Rejected in favor of one path.

### D2: Shared image roster and decode chain

Add `src/comicimage.{h,cpp}` owning:
- the common comic page extension roster: the union of MuPDF's CBZ image
  extensions and Qt's `ico` (`png`, `jpg`, `jpeg`, `gif`, `bmp`, `ico`, `tif`,
  `tiff`, `jp2`, `jpx`, `j2k`, `jb2`, `jbig2`, `pnm`, `pbm`, `pgm`, `ppm`,
  `pam`, `jxr`, `wdp`, `hdp`, case-insensitive);
- `decodeComicImage(bytes)`: first try Qt `QImageReader` over a `QBuffer`
  (with `setAutoTransform(true)` for EXIF-oriented formats if supported),
  then fall back to MuPDF `fz_new_image_from_buffer`/
  `fz_get_pixmap_from_image` under the existing process-wide MuPDF lock
  (`src/mupdfcontext.h`), converting the pixmap to `QImage::Format_RGB888`
  consistent with current engine output. Qt stays primary so common pages
  keep CBR/CB7's lock-free Qt path; MuPDF is entered only for formats Qt
  cannot decode.
- `probeComicImageSize(bytes)`: header-only dimensions via Qt reader size or
  MuPDF's header parse of the compressed image, without rendering pixels.

The roster is intentionally comic-specific: standalone TIFF remains a MuPDF
document and `ImageFolder` keeps its narrower standalone raster list.

### D3: Header-only dimensions with fallback

During `ComicEngine::open()`'s existing single archive pass, for each image
entry read just the prefix needed to probe the header (up to a bounded cap,
e.g. 256 KB), store `PageInfo` in `m_dimCache`, then skip the rest of the
entry. If a format's dimensions cannot be determined from that prefix, leave
the cache entry absent and fall back to the existing bounded/full extraction
path when `pageDimensions()` is called. `computeLayout()` therefore gets
all dimensions without full page decodes for normal archives, and
`pageDimensions()` never scales or rotates.

### D4: Preserve MuPDF decode fallback behavior

The fallback applies image orientation and produces opaque RGB888 like the
existing CBZ path; tests cover a portrait JPEG with EXIF orientation and a
mixed archive with PNG/JPEG/TIFF/PNM pages. If a MuPDF fallback decode fails,
the page renders blank/warns instead of failing the whole document, matching
MuPDF's CBZ per-page behavior.

## Risks / Trade-offs

- **[Risk] Qt and MuPDF color/EXIF handling differ for common formats** -
  Mitigation: Qt `QImageReader` with auto-transform for EXIF; keep
  `convertToFormat(RGB888)`; document residual ICC difference and test
  orientation fixture.
- **[Risk] MuPDF fallback serializes on the shared context lock** -
  Mitigation: only exotic formats enter MuPDF; common comic pages stay on
  lock-free Qt decoding.
- **[Risk] Header prefix cap misses dimensions for unusual images** -
  Mitigation: bounded fallback to full extraction per-page stays correct,
  just slower for those pages.
- **[Risk] Per-page archive reopen still scans headers for rendering** -
  Mitigation: viewer page cache bounds revisits; dimension probe no longer
  triggers a full-document decode at open, which is the dominant regression.

## Platform-Specific Code

Shared `ComicEngine` and `comicimage` code on both platforms. Windows
continues to open archives with `archive_read_open_filename_w` for Unicode
paths; Linux uses UTF-8 paths. Both link the same Qt/Qt6 Widgets sources,
MuPDF shared context lock, and libarchive; no platform viewer changes are
needed. CMake adds `src/comicimage.cpp` to the plugin and all harness targets
that compile `ComicEngine`.

## Migration Plan

Routing change only; no stored data migration. Rollback is a revert of the
dispatcher route and `ComicEngine` decode/dimension changes (CBZ returns to
MuPDF). Tests/fixtures and AGENTS/spec updates land with the change.

## Open Questions

None.
