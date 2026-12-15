# Tasks

## 1. Decoder dependencies and shared helper

- [ ] 1.1 Add `libwebp` and `libavif` with feature `dav1d` to `vcpkg.json`; update `CMakeLists.txt` to find/link them on Windows (vcpkg targets) and Linux (pkg-config/CMake with a minimum-version/probe guard), adding the link libraries to the plugin and every harness target that compiles image/comic engines; verify Windows x64 configure/build and record Linux configure status
- [ ] 1.2 Add `src/rastercodec.{h,cpp}` implementing WebP decode via libwebp and AVIF decode via libavif/dav1d into 8-bit RGB/RGBA `QImage`, including validation, alpha handling, odd dimensions, 10/12-bit down-conversion, and first-frame handling for animated files; add to `CMakeLists.txt` targets and verify it links
- [ ] 1.3 Generate small WebP and AVIF fixtures (still, alpha, odd size, animated) with a documented tool/script under `tools/` and add a harness verifying decode dimensions and pixel checks plus graceful failure on corrupt bytes; verify it passes on Windows

## 2. Standalone images and folder browsing

- [ ] 2.1 Add `webp`/`avif` to `formatdispatcher::isRasterSuffix`, `ImageFolder::isRasterName`, and `EXT="AVIF"` to `SUPPORTED_EXTENSIONS` in `src/plugin.cpp` (verify the detect-string `static_assert` still passes); verify `.webp`/`.avif` route to `ImageEngine` and appear as sibling images
- [ ] 2.2 Update `src/imageengine.cpp` to decode `.webp`/`.avif` through `rastercodec` for open, dimensions, and render (single-page first-frame; preserve GIF animation); verify the standalone harness renders fixture dimensions/scale/rotation and rejects corrupt files
- [ ] 2.3 Update `AGENTS.md`, README build prerequisites, and TD-001 status to reflect the new decoders and advertised formats; verify docs match the actual routing/plugin list

## 3. Comic archive integration and integration checks

- [ ] 3.1 Add `webp`/`avif` to the shared comic page roster and decode chain from `unify-comic-archive-engine` (helper before MuPDF fallback), or wire the equivalent path if that change is not yet merged; verify the same WebP/AVIF fixtures open as pages with identical dimensions/pixels in CBZ, CBR, and CB7 harness cases
- [ ] 3.2 Build the plugin and all harnesses on Windows (x64 and x86 if available), run the new decode/standalone/comic harnesses and existing image/comic harnesses; measure and document the Windows binary size delta
- [ ] 3.3 Configure/build on Linux with system libwebp/libavif packages if available and run the relevant harness/build checks; record results and any libavif version floor in the change notes
