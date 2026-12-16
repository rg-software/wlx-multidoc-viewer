# WLX Multidoc Viewer

A WLX lister plugin for [Total Commander](https://www.ghisler.com/) and
[Double Commander](https://doublecmd.sourceforge.io/) that displays images and numerous electronic document formats. Heavily inspired by [SumatraPDF reader](https://github.com/sumatrapdfreader/sumatrapdf).

## Features

- **Cross-platform**: available on Windows and Linux.

- **Document formats**:

  - fixed-layout (PDF, XPS/OXPS, DJVU/DJV);
  - eBooks (EPUB, FB2, FB2.ZIP/FB2Z, MOBI, CHM);
  - comic books (CBZ, CBR, CB7) and multi-page TIFF;
  - images (JPEG, PNG, GIF, BMP, ICO, WebP, AVIF).

  Verified over generated `examples` and
  real-world files.

- **Paged & continuous modes**: single-page view or continuous scrolling with a
  scrollbar that covers the whole document, accurate even for very long or
  high-zoom files.

- **Single-page & double-page modes**: show one or two pages side by side.
  Optionally use the double-page mode from the second page of the document.

- **Fit, zoom, & rotation**: fit-to-page / fit-to-width / manual, zoom in/out, rotation.

- **Sidebar**: table of contents for PDF/EPUB/CHM documents and bookmarks.

- **Text selection & find**: select text with the mouse and copy it, search
  across pages with per-match highlights in documents with a text layer
  (PDF, EPUB, XPS, CHM).
  
- **Folder browsing**: navigate between images in the current folder using Next and Previous buttons.

- **Themes**: customizable light and dark modes.

- **Printing**: page range and copies through the host print dialog.

- **DPI aware**: renders at the host's effective display scale.

## Setup

**Windows**: Binary plugin archives come with the setup script (`pluginst.inf`). Just enter the archive in Total Commander, and confirm installation.

**Linux**: unpack the release archive into `~/.local/share/doublecmd/plugins/multidoc/`, then register it in Double Commander (*Configuration → Options → Plugins → Lister plugins → Add*).

## Hotkeys

| Key | Action |
| ----- | -------- |
| `Right` / `PgDn` / `Space`, `Left` / `PgUp` / `Shift+Space` | Next / previous page |
| `Up` / `Down` | Scroll line-wise (continuous) |
| `Home` / `End` | First / last page |
| `V` | Toggle paged / continuous mode |
| `B` | Toggle single / double / skip cover double mode |
| `Shift+B` | Toggle bookmark |
| `Shift+V` | Cycle fit mode (page / width / 100%) |
| `F3` / `Shift+F3` | Next / previous search match |
| `F12` | Show / hide sidebar |
| `+` / `-` / `Numpad 0` or `/` | Zoom in / out / reset |
| `R` / `Shift+R` | Rotate clockwise / counter-clockwise |
| Mouse wheel | Smooth scroll (continuous) / page turn (paged) |
| `Ctrl`+click | Navigate a link |
| Left-drag | Pan, or select text when starting on selectable text |

## Requirements

- **Windows**: Visual Studio 2026 with Build Tools,
  CMake 4.2+ (required for the VS 2026 generator), and [vcpkg](https://vcpkg.io/).
- **Linux**: Ninja, Qt 6, and the system packages listed below. CMake 3.25+
  is required for the `--preset` flows; CMake 3.20+ still works for a plain
  `cmake -S . -B build` configure.
- **MuPDF (Linux)**: the MuPDF system package `libmupdf-dev` must be 1.23+
  (meaning Ubuntu 24.04+ or Debian 13+). Note that Ubuntu's MuPDF package lives in the
  `universe` archive, and distributions shipping an older MuPDF can build a
  newer one from the `vcpkg` overlay port.

## Dependencies

Everything for Windows comes from the `vcpkg.json` manifest. On Linux, install the system packages as follows:

```bash
# Debian / Ubuntu
sudo apt install build-essential cmake ninja-build ca-certificates \
    qt6-base-dev libmupdf-dev libdjvulibre-dev libchm-dev libarchive-dev \
    libfreetype-dev libjpeg-dev zlib1g-dev libopenjp2-7-dev \
    libharfbuzz-dev libpng-dev libjbig2dec0-dev libmujs-dev libgumbo-dev \
    libwebp-dev libwebpdemux2 libavif-dev

# Fedora
sudo dnf install gcc-c++ cmake ninja-build ca-certificates \
    qt6-qtbase-devel mupdf-devel djvulibre-devel chmlib-devel libarchive-devel \
    libwebp-devel libavif-devel

# Arch
sudo pacman -S --needed base-devel cmake ninja ca-certificates \
    qt6-base mupdf djvulibre chmlib libarchive libwebp libavif
```

On Debian/Ubuntu the extra codec packages are required because `libmupdf-dev` is
a static library with no declared dependencies; the build links it via
`pkg-config --static`. The `ca-certificates` package is only needed in minimal build
environments (containers, chroots, sbuild) where a CA bundle may not be
installed. Packages `libarchive-dev`/`libarchive-devel`/`libarchive` provide the
comic-engine archive backend for RAR5/ZIP/7z; RAR4 (including solid archives)
uses the vendored unarr decoder built from `third_party/unarr/`.

## Third-party components

The Windows plugin statically links Qt6, MuPDF, DjVuLibre, libarchive, CHMLib,
libwebp, libavif + dav1d, and the vendored **unarr** RAR4 decoder. unarr is
licensed under the GNU Lesser General Public License v3 (`COPYING` and
`AUTHORS` in `third_party/unarr/`, source provenance in `VENDORED.md`);
distributions linking it statically must include the LGPLv3 notices and a
relinkable form/corresponding source as required by that license.

## Building


```bash
# Windows (MSVS Developer Shell)
BuildMakeSetup.bat

# Linux
./BuildMakeSetup.sh
```
The resulting package will be produced in the `dist` directory.
