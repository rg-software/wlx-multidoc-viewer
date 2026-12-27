// Headless tolerant-FB2-open harness.
//
// Usage: harness-fb2repair [examples-dir]
//
// Exercises the FB2 XML attribute repair and the zero-page defensive decline:
//   - unit checks of repairFb2Xml (duplicated '=' inside start tags only,
//     quoted values and comments untouched, valid input unchanged);
//   - examples/fb2-double-eq.fb2 (windows-1251, l:href=="..." typo as in the
//     reported Rabelais book) opens with real pages via the tolerant retry;
//   - examples/fb2-double-eq.fb2.zip opens through Fb2ZipEngine's
//     MuPdfEngine::openBuffer path with the same repaired content;
//   - examples/sample.fb2 opens in phase 1 only (no unnecessary repair);
//   - examples/fb2-unrepairable.fb2 and a valid but empty FB2 body decline
//     cleanly (open() == false, pageCount() == 0) instead of producing a
//     blank 0-page viewer panel.
// PASS when every property holds. SKIPs (exit 0) when fixtures are absent.

#include "fb2repair.h"
#include "fb2zipengine.h"
#include "mupdfengine.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>

#include <cstdio>

static int g_failures = 0;

static void check(bool ok, const char* what) {
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    std::fflush(stdout);
    if (!ok)
        ++g_failures;
}

static void checkRepairUnit() {
    std::printf("repairFb2Xml unit checks:\n");
    {
        const QByteArray in = "<p><a l:href==\"http://example.invalid/\">x</a></p>";
        const QByteArray expected = "<p><a l:href=\"http://example.invalid/\">x</a></p>";
        QByteArray out;
        check(repairFb2Xml(in, &out) && out == expected,
              "collapse duplicated '=' in an attribute");
    }
    {
        const QByteArray in = "<a href = = 'x' title=\"a == b\" />";
        const QByteArray expected = "<a href = 'x' title=\"a == b\" />";
        QByteArray out;
        check(repairFb2Xml(in, &out) && out == expected,
              "collapse spaced duplicate '=' and preserve quoted values");
    }
    {
        const QByteArray in = "<!-- a == b --><![CDATA[x==y]]><a l:href==\"z\"/>";
        const QByteArray expected = "<!-- a == b --><![CDATA[x==y]]><a l:href=\"z\"/>";
        QByteArray out;
        check(repairFb2Xml(in, &out) && out == expected,
              "leave comments/CDATA untouched, repair start tag");
    }
    {
        const QByteArray in = "<a href=\"x == y\"/>plain == text";
        QByteArray out = "sentinel";
        check(!repairFb2Xml(in, &out) && out.isEmpty(),
              "valid content is unchanged and output cleared");
    }
    {
        // Non-UTF-8 bytes must survive byte-for-byte.
        const QByteArray in = QByteArray("<p>\xD0\xA2\xD0\xB5\xD1\x81\xD1\x82</p>"
                                         "<a l:href==\"z\"/>");
        const QByteArray expected = QByteArray("<p>\xD0\xA2\xD0\xB5\xD1\x81\xD1\x82</p>"
                                               "<a l:href=\"z\"/>");
        QByteArray out;
        check(repairFb2Xml(in, &out) && out == expected,
              "non-ASCII bytes preserved verbatim");
    }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    checkRepairUnit();

    const QDir dir(argc >= 2 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("examples"));
    const QString doubleEq = dir.filePath("fb2-double-eq.fb2");
    if (!QFile::exists(doubleEq)) {
        std::printf("SKIP: fixtures not generated in %s\n", qPrintable(dir.path()));
        return g_failures;
    }

    std::printf("reported failure mode:\n");
    {
        MuPdfEngine e;
        const bool ok = e.open(doubleEq);
        check(ok, "FB2 with l:href== opens");
        check(ok && e.usedFb2Repair(), "opened via tolerant FB2 repair");
        const int pages = e.pageCount();
        std::printf("  pages=%d\n", pages);
        check(pages > 0, "nonzero page count");
        bool foundCyrillic = false;
        for (int p = 1; p <= pages; ++p) {
            if (e.extractText(p).contains(QStringLiteral("Гаргантюа")))
                foundCyrillic = true;
        }
        check(foundCyrillic, "windows-1251 Cyrillic text extracted");
        check(pages > 0 && !e.renderPage(1, 1.0f).isNull(), "page 1 renders");
    }
    {
        const QString zipPath = dir.filePath("fb2-double-eq.fb2.zip");
        Fb2ZipEngine e;
        const bool ok = e.open(zipPath);
        check(ok, "FB2-in-zip with l:href== opens");
        check(ok && e.usedFb2Repair(), "buffer path used tolerant FB2 repair");
        const int pages = e.pageCount();
        std::printf("  zip pages=%d\n", pages);
        check(pages > 0, "zip has nonzero page count");
        bool foundCyrillic = false;
        for (int p = 1; p <= pages; ++p) {
            if (e.extractText(p).contains(QStringLiteral("Гаргантюа")))
                foundCyrillic = true;
        }
        check(foundCyrillic, "zip windows-1251 Cyrillic text extracted");
    }

    std::printf("phase-1-only control:\n");
    {
        MuPdfEngine e;
        const bool ok = e.open(dir.filePath("sample.fb2"));
        check(ok && !e.usedFb2Repair() && e.pageCount() > 0,
              "valid FB2 opens without repair");
    }

    std::printf("defensive zero-page decline:\n");
    {
        MuPdfEngine e;
        const bool ok = e.open(dir.filePath("fb2-unrepairable.fb2"));
        check(!ok && !e.isOpen() && e.pageCount() == 0,
              "unrepairable FB2 declines with 0 pages");
    }
    {
        // A structurally valid PDF with zero pages: fz_count_pages succeeds
        // with 0, which must still decline rather than show a blank viewer.
        MuPdfEngine e;
        const QByteArray emptyPdf =
            "%PDF-1.4\n"
            "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n"
            "2 0 obj\n<< /Type /Pages /Kids [] /Count 0 >>\nendobj\n"
            "trailer\n<< /Root 1 0 R /Size 3 >>\n%%EOF\n";
        const bool ok = e.openBuffer(emptyPdf, QStringLiteral("empty.pdf"));
        check(!ok && !e.isOpen() && e.pageCount() == 0,
              "valid 0-page PDF declines with 0 pages");
    }

    std::printf("%s: %d failure(s)\n", g_failures ? "FAIL" : "PASS", g_failures);
    return g_failures ? 1 : 0;
}
