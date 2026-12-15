# Proposal

## Why

CBR and CBZ are only containers, but the viewer routes them to different
engines: `.cbz` goes through MuPDF's CBZ handler while `.cbr`/`.cb7` go through
`ComicEngine` (libarchive + Qt). The same image therefore behaves differently
depending on the wrapper (for example TIFF pages render in CBZ but are skipped
in CBR), and future codec work would otherwise have to be duplicated in two
places. Routing CBZ to `ComicEngine` also exposes its full-render dimension
probe, which would make opening large CBZs slow.

## What Changes

- Route `.cbz` to `ComicEngine` alongside `.cbr`/`.cb7`; `.zip` stays with
  `Fb2ZipEngine` and MuPDF remains for documents, not CBZ archives.
- Add a container-independent comic page-image layer: one shared extension
  roster and one decode path used by every archive. Qt decodes common raster
  formats; MuPDF image decoding is the fallback for formats Qt cannot decode
  (TIFF, JPEG 2000, JBIG2, PNM, JXR, ...), so moving CBZ off MuPDF loses no
  currently rendered pages.
- Make page dimension probing header-only and cache it at open, instead of
  rendering every page at 1x during the first layout.
- Add cross-container regression coverage showing identical image sets in
  CBZ/CBR/CB7 produce identical page order, dimensions, and rendered pixels.

## Capabilities

### Modified Capabilities

- `comic-archive-support`: CBZ joins the comic archive contract; page
  enumeration and rendering become container-independent; page dimensions are
  available without full-resolution page decodes.

## Impact

- `src/formatdispatcher.cpp`, `src/comicengine.{h,cpp}`, new shared comic
  image decode/dimension helper (`src/comicimage.{h,cpp}`).
- `CMakeLists.txt` - add new source files to the plugin and all harness
  targets that compile comic engines.
- `tests/`, `examples/`, `tools/` - mixed-format archive fixtures and harness.
- `AGENTS.md` and specs - updated routing and decode documentation. No new
  third-party dependency (libarchive, MuPDF, and Qt are already linked on
  both Windows and Linux).
