#ifndef DOCUMENT_THEME_H
#define DOCUMENT_THEME_H

// Document-body theming shared by the document engines. Reflowable formats are
// styled through an internal stylesheet (built here); fixed-layout pages are
// recolored only when they are effectively monochrome, so documents that carry
// real color are preserved. The light palette is black-on-white, which makes
// every transform below an identity — no switch is needed.

#include "viewer_settings.h"

#include <QImage>

#include <algorithm>
#include <cstdint>
#include <string>

namespace documenttheme {

// A pixel is "colored" when its channel spread exceeds this; a page is treated
// as monochrome when the colored fraction stays at or below the cutoff.
inline constexpr int kChromaThreshold = 24;
inline constexpr double kColoredFractionMax = 0.005;

// True when the image is effectively monochrome (gray text/scans/line art) and
// therefore safe to recolor with the theme's document colors.
inline bool isMonochrome(const QImage& img) {
    if (img.isNull())
        return false;
    const QImage src = (img.format() == QImage::Format_RGB888)
                           ? img
                           : img.convertToFormat(QImage::Format_RGB888);
    const int w = src.width();
    const int h = src.height();
    if (w <= 0 || h <= 0)
        return false;

    // Sample at most ~1M pixels so very large renders stay cheap.
    const int step = std::max(1, (w * h) / 1000000);
    long long colored = 0;
    long long total = 0;
    for (int y = 0; y < h; ++y) {
        const uchar* row = src.constScanLine(y);
        for (int x = 0; x < w; x += step) {
            const uchar* p = row + static_cast<size_t>(x) * 3;
            const int r = p[0], g = p[1], b = p[2];
            const int mx = std::max({r, g, b});
            const int mn = std::min({r, g, b});
            ++total;
            if (mx - mn > kChromaThreshold)
                ++colored;
        }
    }
    return total > 0 && static_cast<double>(colored) / static_cast<double>(total) <= kColoredFractionMax;
}

// Remaps each pixel's luminance between `text` (black) and `bg` (white).
// Identity when text is black and bg is white (the light palette).
inline void applyDuotone(QImage& img, uint32_t text, uint32_t bg) {
    if (img.isNull())
        return;
    if (img.format() != QImage::Format_RGB888)
        img = img.convertToFormat(QImage::Format_RGB888);
    const int tr = static_cast<int>((text >> 16) & 0xFF);
    const int tg = static_cast<int>((text >> 8) & 0xFF);
    const int tb = static_cast<int>(text & 0xFF);
    const int br = static_cast<int>((bg >> 16) & 0xFF);
    const int bgc = static_cast<int>((bg >> 8) & 0xFF);
    const int bb = static_cast<int>(bg & 0xFF);
    const int w = img.width();
    const int h = img.height();
    for (int y = 0; y < h; ++y) {
        uchar* row = img.scanLine(y);
        for (int x = 0; x < w; ++x) {
            uchar* p = row + static_cast<size_t>(x) * 3;
            const int lum = (77 * p[0] + 150 * p[1] + 29 * p[2]) >> 8; // 0..255
            p[0] = static_cast<uchar>(tr + ((br - tr) * lum) / 255);
            p[1] = static_cast<uchar>(tg + ((bgc - tg) * lum) / 255);
            p[2] = static_cast<uchar>(tb + ((bb - tb) * lum) / 255);
        }
    }
}

// Applies the active palette's document theme to a rendered page in place.
inline void applyToRenderedPage(QImage& img) {
    const viewer_settings::Palette& p = viewer_settings::activePalette();
    if (p.documentBg == 0xFFFFFFu && p.documentText == 0x000000u)
        return; // light theme: identity
    if (!isMonochrome(img))
        return;
    applyDuotone(img, p.documentText, p.documentBg);
}

// 0x00RRGGBB -> "#RRGGBB".
inline std::string hexColor(uint32_t c) {
    static const char* digits = "0123456789ABCDEF";
    std::string s = "#";
    for (int shift = 20; shift >= 0; shift -= 4)
        s += digits[(c >> shift) & 0xF];
    return s;
}

// Linear blend: `percentOfB` (0..100) of color b over color a. Lets stylesheets
// derive subtle surfaces/borders from the document palette so they stay
// readable in both light and dark themes.
inline uint32_t mixColor(uint32_t a, uint32_t b, int percentOfB) {
    percentOfB = std::clamp(percentOfB, 0, 100);
    const int ar = (a >> 16) & 0xFF, ag = (a >> 8) & 0xFF, ab = a & 0xFF;
    const int br = (b >> 16) & 0xFF, bg = (b >> 8) & 0xFF, bb = b & 0xFF;
    const int r = ar + (br - ar) * percentOfB / 100;
    const int g = ag + (bg - ag) * percentOfB / 100;
    const int bl = ab + (bb - ab) * percentOfB / 100;
    return (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) |
           static_cast<uint32_t>(bl);
}

// Internal stylesheet for reflowable documents, built from the palette. The
// background is set on `html` (a document's own body background covers it) and
// the text color on `body` (elements that set their own color keep it).
//
// `table { width: 100% }` works around a stock-MuPDF table-layout collapse:
// for a colspan-only table (e.g. pandoc wrapping a whole chapter in one
// <table><td colspan="2">), table_grid_complete() seeds the unknown columns
// from the cell's MINIMUM width and discards its maximum, so the auto-layout
// branch sizes the table to min-content — one CJK character per line. A
// defined width takes the distribution branch instead and the table spans
// the available width. Side effect: shrink-to-fit tables stretch full
// width; acceptable here because publisher CSS is already off for reflowables.
//
// The layout-safety rules below are the reader baseline for reflowable EPUB/
// MOBI/HTML bodies (publisher CSS is disabled). `pre-wrap` + `overflow-wrap`
// keep long code lines and unbreakable URL/path tokens inside the page width;
// MuPDF supports both. `display: block` on images makes each image occupy its
// own line, so MuPDF's line-level pagination moves a whole image that would
// not fit in the remaining page space to the next page instead of splitting
// it. MuPDF also shrinks images to page width/height on its own, so no vh or
// max-height rule is needed. Break/max-width declarations are kept as standard
// CSS hints for other HTML engines, though stock MuPDF ignores them.
inline std::string reflowCss() {
    const viewer_settings::Palette& p = viewer_settings::activePalette();
    return "html, body { background-color: " + hexColor(p.documentBg) +
           "; } body { color: " + hexColor(p.documentText) +
           "; } table { width: 100%; }"
           " img { display: block; max-width: 100%; height: auto;"
           " break-inside: avoid; page-break-inside: avoid; }"
           " pre, code, tt, kbd, samp, xmp, listing, plaintext {"
           " white-space: pre-wrap; overflow-wrap: break-word;"
           " word-wrap: break-word; max-width: 100%; box-sizing: border-box; }"
           " th, td { overflow-wrap: break-word; word-wrap: break-word; }";
}

} // namespace documenttheme

#endif // DOCUMENT_THEME_H
