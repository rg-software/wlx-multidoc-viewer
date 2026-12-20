// Headless regression for system-font fallback (trim-binary-size follow-up).
//
// The trimmed libmupdf build embeds no CJK fonts, so font-less documents
// (EPUB/CHM) depend on the system-font hooks installed on the shared
// context (src/systemfonts.h). Without them, CJK glyphs render as hollow
// .notdef boxes while the text layer stays correct. This harness verifies
// the hooks end-to-end through MuPDF's public API: the fallback/CJK loaders
// must return a font that actually encodes the script's sample character.
//
// Usage: harness-cjkfallback <file>   (file must contain CJK text)

#include "mupdfcontext.h"
#include "mupdfengine.h"

#include <QCoreApplication>
#include <cstdio>

namespace {

bool isCjk(unsigned short ch)
{
    return (ch >= 0x2E80 && ch <= 0x9FFF) || (ch >= 0xF900 && ch <= 0xFAFF) ||
           (ch >= 0xAC00 && ch <= 0xD7AF);
}

int countCjk(const QString& text)
{
    int n = 0;
    for (const QChar& c : text)
        if (isCjk(c.unicode()))
            ++n;
    return n;
}

// Widest text line (points) on the page, from selectable-text word boxes.
double widestLine(const PageText& page)
{
    double best = 0;
    int line = -1;
    double x0 = 0, x1 = 0;
    auto flush = [&]() {
        if (line >= 0)
            best = qMax(best, x1 - x0);
    };
    for (const TextWord& w : page.words) {
        if (w.lineIndex != line) {
            flush();
            line = w.lineIndex;
            x0 = w.bbox.left();
            x1 = w.bbox.right();
        } else {
            x0 = qMin(x0, w.bbox.left());
            x1 = qMax(x1, w.bbox.right());
        }
    }
    flush();
    return best;
}

// True when `font` encodes `codepoint` to a real glyph (not .notdef).
bool covers(fz_context* ctx, fz_font* font, int codepoint)
{
    return font && fz_encode_character(ctx, font, codepoint) != 0;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    if (argc < 2) {
        std::printf("usage: harness-cjkfallback <file>\n");
        return 2;
    }

    MuPdfEngine engine;
    if (!engine.open(QString::fromLocal8Bit(argv[1]))) {
        std::printf("FAIL open %s\n", argv[1]);
        return 1;
    }
    int bestPage = 0;
    int bestCjk = 0;
    for (int p = 1; p <= engine.pageCount(); ++p) {
        const int n = countCjk(engine.extractText(p));
        if (n > bestCjk) {
            bestCjk = n;
            bestPage = p;
        }
    }
    if (bestPage == 0) {
        std::printf("FAIL no CJK text found in document\n");
        return 1;
    }

    bool ok = true;
    {
        std::lock_guard<std::mutex> lock(sharedMuPdfMutex());
        fz_context* ctx = sharedMuPdfContext();

        fz_font* kana = fz_load_fallback_font(ctx, UCDN_SCRIPT_HIRAGANA,
                                              FZ_LANG_ja, 1, 0, 0);
        const bool kanaOk = covers(ctx, kana, 0x3042);
        std::printf("fallback HIRAGANA/ja: %s%s\n",
                    kana ? fz_font_name(ctx, kana) : "(null)",
                    kanaOk ? "" : " [does not cover U+3042]");
        ok = ok && kanaOk;
        // NOTE: fz_load_fallback_font returns the context-cached font
        // without a keep — do NOT drop it (dropping frees the cached font
        // and later layout use-after-frees). fz_load_system_cjk_font below
        // transfers ownership, so that one is dropped.

        fz_font* han = fz_load_fallback_font(ctx, UCDN_SCRIPT_HAN,
                                             FZ_LANG_UNSET, 1, 0, 0);
        const bool hanOk = covers(ctx, han, 0x6F22);
        std::printf("fallback HAN: %s%s\n", han ? fz_font_name(ctx, han) : "(null)",
                    hanOk ? "" : " [does not cover U+6F22]");
        ok = ok && hanOk; // borrowed cached font: no drop (see above)

        fz_font* cjk = fz_load_system_cjk_font(ctx, "SourceHanSerif",
                                               FZ_ADOBE_JAPAN, 1);
        const bool cjkOk = covers(ctx, cjk, 0x6F22);
        std::printf("cjk JAPAN serif: %s%s\n",
                    cjk ? fz_font_name(ctx, cjk) : "(null)",
                    cjkOk ? "" : " [does not cover U+6F22]");
        ok = ok && cjkOk;
        if (cjk)
            fz_drop_font(ctx, cjk);
    }

    // Line-break regression: the fixture wraps its chapter in a colspan
    // table, which stock MuPDF auto-lays-out at min-content width (one CJK
    // char per line) unless the table has a defined width. The widest line
    // on the densest CJK page must be a substantial fraction of the A5 text
    // width (~348pt), not the collapsed ~33pt.
    const double wide = widestLine(engine.pageText(bestPage));
    std::printf("widest line on page %d: %.0fpt\n", bestPage, wide);
    ok = ok && wide > 150.0;

    std::printf("RESULT: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
