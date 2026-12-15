// Headless issue-#21 repro harness (epub issues).
//
// Usage: harness-epub21 <examples-dir>
//
// Probes the three sub-reports without needing Total Commander:
//   1. links: epub21-links.epub exposes internal text<->notes links;
//      epub21-fb2notes.fb2 exposes its l:href endnote link.
//   2. strictness: epub21-bad-ncx.epub (reporter's <contentsrc=/> typo),
//      epub21-unclosed.epub (truly unclosed tag), and epub21-misnested.epub
//      (mismatched close tags) open with nonzero page count via the tolerant
//      OPF TOC-stripping retry; malformed OPF/container control fixtures still
//      decline.
//   3. stray .txt: epub21-txt.epub (extra about.txt/list.txt/
//      calibre_bookmarks.txt, unlisted in the manifest) reports open()
//      success and page count.
// Plus a unit-level round-trip check of the OPF TOC-stripping archive repair.

#include "epubrepair.h"
#include "mupdfengine.h"
#include "viewercontroller.h"

#include <archive.h>
#include <archive_entry.h>
#include <QCoreApplication>
#include <QFile>
#include <QMap>
#include <QVector>

#include <cstdio>
#include <memory>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what);
    if (!ok)
        ++g_failures;
}

void dumpLinks(MuPdfEngine& engine, int pages) {
    for (int p = 1; p <= pages; ++p) {
        const QVector<LinkItem> links = engine.pageLinks(p);
        std::printf("  page %d: %d link(s)\n", p, static_cast<int>(links.size()));
        for (const LinkItem& l : links) {
            std::printf("    destPage=%d anchorY=%.3f uri=\"%s\" bbox=[%.0f,%.0f %.0fx%.0f]\n",
                        l.destPage, static_cast<double>(l.anchorY),
                        l.uri.toUtf8().constData(),
                        l.bbox.x(), l.bbox.y(), l.bbox.width(), l.bbox.height());
        }
    }
}

void probeBook(const QString& path, bool dumpAllLinks,
               bool expectOpen = true, bool expectRetry = false) {
    MuPdfEngine engine;
    const bool opened = engine.open(path);
    std::printf("OPEN %s: %s\n", qUtf8Printable(path), opened ? "yes" : "NO");
    if (!expectOpen) {
        check(!opened, "malformed container/OPF control is declined");
        return;
    }
    if (!opened) {
        check(false, "book opens");
        return;
    }
    check(engine.usedTolerantEpubRetry() == expectRetry,
          expectRetry ? "opened via tolerant TOC-strip retry"
                      : "opened via phase 1 only (no retry)");
    const int pages = engine.pageCount();
    std::printf("  pages=%d\n", pages);
    check(pages > 0, "page count nonzero");
    const QVector<OutlineItem> outline = engine.outline();
    std::printf("  outline top-level entries=%d\n", static_cast<int>(outline.size()));
    if (dumpAllLinks)
        dumpLinks(engine, pages);
    engine.close();
}

static bool loadFixture(const QString& path, QByteArray* out) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    *out = file.readAll();
    return true;
}

static bool readZipMap(const QByteArray& bytes, QMap<QByteArray, QByteArray>* out) {
    out->clear();
    struct archive* ar = ::archive_read_new();
    if (!ar)
        return false;
    ::archive_read_support_format_zip(ar);
    if (::archive_read_open_memory(ar, bytes.constData(),
                                   static_cast<size_t>(bytes.size())) != ARCHIVE_OK) {
        ::archive_read_free(ar);
        return false;
    }
    struct archive_entry* ae = nullptr;
    bool ok = true;
    for (;;) {
        int r = ::archive_read_next_header(ar, &ae);
        if (r == ARCHIVE_EOF)
            break;
        if (r != ARCHIVE_OK && r != ARCHIVE_WARN) {
            ok = false;
            break;
        }
        const char* pn = ::archive_entry_pathname_utf8(ae);
        if (!pn)
            pn = ::archive_entry_pathname(ae);
        if (!pn || ::archive_entry_filetype(ae) == AE_IFDIR) {
            ::archive_read_data_skip(ar);
            continue;
        }
        QByteArray data;
        const void* block = nullptr;
        size_t size = 0;
        la_int64_t offset = 0;
        while (true) {
            r = ::archive_read_data_block(ar, &block, &size, &offset);
            if (r == ARCHIVE_EOF)
                break;
            if (r < ARCHIVE_OK) {
                ok = false;
                break;
            }
            data.append(static_cast<const char*>(block), static_cast<int>(size));
        }
        if (!ok)
            break;
        out->insert(QByteArray(pn), data);
    }
    ::archive_read_close(ar);
    ::archive_read_free(ar);
    return ok;
}

static void tolerantRepairUnitCheck(const QString& dir) {
    // A valid EPUB without TOC references must survive the rebuild
    // byte-identically entry for entry.
    {
        QByteArray input;
        check(loadFixture(dir + "/sample.epub", &input), "load sample.epub");
        QMap<QByteArray, QByteArray> before;
        QMap<QByteArray, QByteArray> after;
        check(readZipMap(input, &before), "read sample.epub entries");
        QByteArray rebuilt;
        check(stripEpubTocFromArchive(input, &rebuilt), "rebuild sample.epub");
        check(readZipMap(rebuilt, &after), "read rebuilt sample.epub entries");
        check(before == after, "valid EPUB entries survive surgery byte-identical");
    }

    // A valid EPUB3 nav reference is stripped from the OPF only; all other
    // entries stay byte-identical.
    {
        QByteArray input;
        check(loadFixture(dir + "/epub21-links.epub", &input), "load epub21-links.epub");
        QMap<QByteArray, QByteArray> before;
        QMap<QByteArray, QByteArray> after;
        check(readZipMap(input, &before), "read epub21-links.epub entries");
        QByteArray rebuilt;
        check(stripEpubTocFromArchive(input, &rebuilt), "rebuild EPUB3 nav archive");
        check(readZipMap(rebuilt, &after), "read rebuilt EPUB3 nav entries");
        bool otherSame = before.size() == after.size();
        for (auto it = before.cbegin(); it != before.cend(); ++it) {
            if (it.key() == "OEBPS/content.opf")
                continue;
            if (!after.contains(it.key()) || after.value(it.key()) != it.value())
                otherSame = false;
        }
        check(otherSame, "non-OPF entries byte-identical after nav strip");
        const QByteArray opf = after.value("OEBPS/content.opf");
        check(opf != before.value("OEBPS/content.opf") &&
                  !opf.contains("properties=\"nav\""),
              "OPF nav reference stripped");
    }

    // An EPUB2 spine toc attribute is stripped from the OPF.
    {
        QByteArray input;
        check(loadFixture(dir + "/epub21-bad-ncx.epub", &input), "load epub21-bad-ncx.epub");
        QByteArray rebuilt;
        check(stripEpubTocFromArchive(input, &rebuilt), "rebuild EPUB2 NCX archive");
        QMap<QByteArray, QByteArray> after;
        check(readZipMap(rebuilt, &after), "read rebuilt EPUB2 NCX entries");
        const QByteArray opf = after.value("OEBPS/content.opf");
        check(!opf.contains("toc=\"ncx\""), "OPF spine toc attribute stripped");
    }
}

} // namespace

// Regression for the epub21-malformed-links report (CHAPTER ONE dead):
// followLink used to return early when goToPage(dest) reported "already
// there", so a same-page #fragment link never applied its anchor scroll.
// A tall two-page stub makes the anchor offset observable headlessly.
class StubLinkEngine : public DocumentEngine {
public:
    bool open(const QString&) override { m_open = true; return true; }
    void close() override { m_open = false; }
    bool isOpen() const override { return m_open; }
    int pageCount() const override { return 2; }
    QImage renderPage(int, float, float, int) override { return {}; }
    QString extractText(int) override { return {}; }
    QString metadata(const QString&) const override { return {}; }
    QVector<OutlineItem> outline() const override { return {}; }
    PageInfo pageDimensions(int) const override {
        PageInfo p;
        p.width = 200;
        p.height = 2000;
        return p;
    }
    QVector<LinkItem> pageLinks(int page) override {
        QVector<LinkItem> out;
        if (page == 1) {
            LinkItem self; // CHAPTER ONE shape: same page + mid-page anchor
            self.bbox = QRectF(10, 10, 50, 10);
            self.destPage = 1;
            self.anchorY = 0.5f;
            out.append(self);
            LinkItem cross; // NOTES shape: another page, page top
            cross.bbox = QRectF(10, 30, 50, 10);
            cross.destPage = 2;
            out.append(cross);
        }
        return out;
    }

private:
    bool m_open = false;
};

void controllerSamePageLinkCheck() {
    ViewerController controller;
    controller.closeDocument();
    controller.setEngine(std::make_unique<StubLinkEngine>());
    if (!controller.openDocument(QStringLiteral("stub.pdf"))) {
        check(false, "controller opens stub document");
        return;
    }
    controller.goToPage(1);
    const int scrolled = controller.followLink(1, 0, 0);
    check(scrolled > 0, "same-page anchor link scrolls to its anchor");
    const int top = controller.followLink(2, 0, scrolled);
    Q_UNUSED(top);
    controller.goToPage(1);
    const int across = controller.followLink(1, 1, 0);
    check(across != 0 || controller.currentPage() == 2,
          "cross-page link leaves page 1");
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc < 2) {
        std::printf("usage: harness-epub21 <examples-dir>\n");
        return 2;
    }
    const QString dir = QString::fromLocal8Bit(argv[1]);

    std::printf("== 0. tolerant repair unit ==\n");
    tolerantRepairUnitCheck(dir);

    std::printf("== 1. links ==\n");
    probeBook(dir + "/epub21-links.epub", true);
    probeBook(dir + "/epub21-fb2notes.fb2", true);

    std::printf("== 2. strictness ==\n");
    probeBook(dir + "/epub21-bad-ncx.epub", false, true, true);
    probeBook(dir + "/epub21-unclosed.epub", false, true, true);
    probeBook(dir + "/epub21-misnested.epub", false, true, true);
    probeBook(dir + "/epub21-bad-opf.epub", false, false);
    probeBook(dir + "/epub21-bad-container.epub", false, false);

    std::printf("== 3. stray txt ==\n");
    probeBook(dir + "/epub21-txt.epub", false);

    std::printf("== 4. malformed body links ==\n");
    probeBook(dir + "/epub21-malformed-links.epub", true);

    std::printf("== 5. controller same-page anchor ==\n");
    controllerSamePageLinkCheck();

    std::printf("RESULT: %s\n", g_failures == 0 ? "PASS" : "FAIL");
    return g_failures == 0 ? 0 : 1;
}
