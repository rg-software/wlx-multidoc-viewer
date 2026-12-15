# Proposal

## Why

The viewer cannot display modern raster formats: the trimmed Qt build has no
WebP or AVIF image plugin, MuPDF has no decoder for either, `.webp` is
advertised in the detect string while nothing routes it (TD-001), and `.avif`
is neither advertised nor routed. The same images fail standalone and inside
comic archives, leaving users to convert files before viewing.

## What Changes

- Add decode-only dependencies: `libwebp` for WebP and `libavif` with the
  `dav1d` decoder for AVIF, on Windows through vcpkg and on Linux through
  system CMake/pkg-config discovery.
- Add shared raster decode helpers that turn WebP/AVIF bytes into `QImage`
  (8-bit RGB/RGBA, alpha handled, first frame for animated files).
- Wire `.webp` and `.avif` through standalone `ImageEngine`, image-folder
  sibling scanning, raster routing, and the detect string
  (`EXT="AVIF"`; existing `EXT="WEBP"` becomes honest).
- Wire both formats into the shared comic page-image layer so CBZ/CBR/CB7
  handle them identically.
- Animated WebP/AVIF in-place playback and encoding are out of scope;
  multi-frame files display as a single page showing the first frame (GIF
  animation stays unchanged).

## Capabilities

### Modified Capabilities

- `image-engine`: standalone image contract adds `.webp` and `.avif` and
  defines single-page first-frame behavior.
- `image-folder-browsing`: sibling roster adds `.webp` and `.avif` while
  TIFF stays a document, not a sibling.
- `comic-archive-support`: comic archives treat WebP/AVIF entries as pages
  identically across CBZ/CBR/CB7.

## Impact

- Dependencies/build: `vcpkg.json` adds `libwebp` and `libavif` (feature
  `dav1d`); `CMakeLists.txt` locates/links them on Windows and Linux and adds
  new decode source files to the plugin and all harness targets.
- Code: new shared raster decode helper, `src/imageengine.cpp`,
  `src/imagefolder.cpp`, `src/formatdispatcher.cpp`, `src/plugin.cpp`, and
  the shared comic image decoder from `unify-comic-archive-engine`.
- Tests/fixtures/tools, `AGENTS.md`, and the advertised-format docs/specs.
- Both platforms share the decoder behavior; Windows links statically via
  vcpkg, Linux uses distro libs. Binary size grows modestly.
