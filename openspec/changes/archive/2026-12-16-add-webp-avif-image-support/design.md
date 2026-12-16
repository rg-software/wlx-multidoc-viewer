# Design

## Context

See `proposal.md` - Why. The current Qt build exposes only built-in
PNG/BMP/PPM/XBM/XPM and `qgif`/`qico`/`qjpeg` plugins; there is no `qwebp` or
`qavif`. MuPDF 1.28 has no WebP or AVIF image decoder. `isRasterSuffix` and
`ImageFolder` cover `jpg/jpeg/png/gif/bmp/ico`, `.webp` is listed in
`SUPPORTED_EXTENSIONS` without being routed, and `.avif` is absent
everywhere. This change depends on `unify-comic-archive-engine`'s shared
comic image layer for archive parity.

## Goals / Non-Goals

**Goals:**
- Decode still (and first-frame animated) WebP and AVIF into `QImage` on both
  platforms with no runtime codec DLLs on Windows.
- Route standalone and comic-archive `.webp`/`.avif` through the same
  decoders and extension rosters so container/format behavior is uniform.
- Keep TIFF standalone behavior unchanged (MuPDF document) and GIF animation
  unchanged.

**Non-Goals:**
- Encoding WebP/AVIF or writing files.
- In-place animation playback for animated WebP/AVIF (first frame on one
  page; GIF in-place playback continues).
- HEIC/JXL or other codecs; ICC/HDR color-managed pipeline beyond 8-bit sRGB
  conversion; changing the trimmed Qt overlay.

## Decisions

### D1: Direct libwebp/libavif helpers instead of a Qt image plugin

Implement a small shared helper (e.g. `src/rastercodec.{h,cpp}`) called by
`ImageEngine` and the shared comic decoder:
- WebP: `WebPGetFeatures` for validation/dimensions then `WebPDecodeRGBA`
  (first frame of an animation via `WebPAnimDecoder` or still decode path as
  appropriate) into a `QImage`.
- AVIF: `avifDecoderCreate`/`SetIOMemory`/`Parse`/`NextImage`, then
  `avifImageYUVToRGB` into 8-bit RGBA/RGB `QImage`, handling alpha, odd
  dimensions, 10/12-bit down-conversion, and orientation/transforms exposed
  by libavif where applicable.

Alternatives considered: rebuilding Qt's overlay with `qtimageformats` and
WebP/AVIF plugins (Windows-only build complexity, Linux system Qt plugin
still may lack AVIF), or deferring AVIF to a future MuPDF patch (not
available upstream). Direct helpers give shared cross-platform behavior and
also work for archive-embedded bytes.

### D2: Dependency resolution and min versions

Windows: add `libwebp` and `libavif` with feature `dav1d` to `vcpkg.json`
(manifest covers x64 and x86 static-md builds); link their CMake targets to
the plugin and every harness target that compiles `ImageEngine`/
`ComicEngine`. Linux: discover `libwebp` and `libavif` via pkg-config/CMake
and link them the same way; add the distro packages to the build docs/CI
prerequisites. Linux pkg-config requires `libavif >= 1.0`, `libwebp`, and `libwebpdemux`
(the Linux configure/build was not available in the implementation
environment and remains host verification). Windows vcpkg resolved libavif
1.4.2 with dav1d 1.5.4 and libwebp 1.6.0; `overlay-ports/dav1d` carries a
small MSVC 14.52 `__has_include_next` preprocessing fix required for that
build. Decode-only `dav1d` avoids the much larger AOM encoder.
Measured Windows x64 release size delta: 25,746,432 -> 27,924,480 bytes
(+2,178,048 bytes / ~2.08 MiB).

### D3: Single-page handling for WebP/AVIF

`ImageEngine` keeps the existing "single document page" contract: still
WebP/AVIF decode to one page; animated WebP/AVIF decode their first frame as
one page (no `isAnimated()`/timers), matching the non-goal. Dimensions come
from the same decode/dimension helper; rendering scales/rotates like other
raster pages.

### D4: Routing and roster updates

- `formatdispatcher::isRasterSuffix` adds `webp` and `avif`;
  `ImageFolder::isRasterName` adds them; `SUPPORTED_EXTENSIONS` adds
  `EXT="AVIF"` (existing `EXT="WEBP"` remains; total stays under 260 chars).
- The shared comic image roster from `unify-comic-archive-engine` adds
  `webp`/`avif`, and its decode chain consults the modern helper before the
  MuPDF fallback. If `unify-comic-archive-engine` is implemented after this
  change, wire the comic half at merge time; the specs here state the final
  contract.
- `ImageEngine` uses `rastercodec` for webp/avif and keeps `QImageReader`
  for the existing formats.

## Risks / Trade-offs

- **[Risk] Binary size growth from libwebp + libavif + dav1d** -
  Mitigation: decode-only dav1d, no AOM; measure Windows binary size after
  build and record it.
- **[Risk] AVIF variants (alpha, 10-bit, grids, animation) mis-decoded** -
  Mitigation: fixture coverage for still/alpha/odd-size files; documented
  first-frame/8-bit behavior; malformed files fail gracefully to no/blank
  image without crashing.
- **[Risk] Linux libavif version/API drift** - Mitigation: explicit
  configure probe/minimum and CI build dependency note; keep helper calls
  within the oldest supported API or guard.
- **[Risk] Detect-string limit** - Mitigation: `static_assert` already
  enforces 260 chars; adding `EXT="AVIF"` leaves headroom.
- **[Risk] TD-001 is only resolved once both routing and decoding land** -
  Mitigation: update TD-001/AGENTS as part of this change.

## Platform-Specific Code

Windows: vcpkg manifest dependencies and static linking into the plugin and
harnesses; no runtime codec DLLs. Linux: system `libwebp`/`libavif` packages
located via pkg-config/CMake, with any API probe kept in `CMakeLists.txt`.
Both platforms share `rastercodec` and the comic/standalone routing logic; no
viewer UI differences.

## Migration Plan

No stored data/config migration. Rollback reverts routing/roster/dependency
changes; files continue to behave as before (unrouted on the affected
platforms). Update `AGENTS.md`, README/build prerequisites, and TD-001 status
when implemented.

## Open Questions

None.
