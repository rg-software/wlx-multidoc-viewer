// Headless ComicInfo metadata/outline harness (add-comicinfo-outline-metadata).
//
// Usage: harness-comicinfo [examples-dir]
//
// Checks:
//   - ComicInfo.xml in CBZ/CBR (solid RAR4)/CB7 exposes book metadata and
//     page bookmarks mapped to 1-based page numbers in page order;
//   - out-of-range Image indices and empty Bookmark attributes are ignored;
//   - activating a bookmark through the real sidebar presenter navigates the
//     real controller to the bookmarked page;
//   - nested uppercase COMICINFO.XML is detected;
//   - missing and malformed ComicInfo.xml fail soft: pages still open and
//     render unchanged, with no metadata or outline.

#include "comicengine.h"
#include "document.h"
#include "sidebar.h"
#include "viewercontroller.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSize>
#include <QString>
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

class FakeSidebarBackend : public SidebarBackend {
public:
    void clearEntries() override { m_titles.clear(); }
    void addEntry(int id, int parentId, const QString& title) override {
        Q_UNUSED(parentId);
        m_titles.append(title);
        m_ids.append(id);
    }
    void selectEntry(int id) override { m_selected = id; }
    void setVisible(bool on) override { m_visible = on; }

    QVector<QString> m_titles;
    QVector<int> m_ids;
    int m_selected = -1;
    bool m_visible = false;
};

// Verifies shared 3-page render behavior and returns the opened engine.
std::unique_ptr<DocumentEngine> openAndCheckPages(const QString& path,
                                                  const char* label) {
    std::printf("== %s ==\n", label);
    auto engine = createEngine(path);
    check(engine && dynamic_cast<ComicEngine*>(engine.get()) != nullptr,
          "routes to ComicEngine");
    if (!engine)
        return engine;
    const bool opened = engine->open(path);
    check(opened, "archive opens");
    if (!opened)
        return engine;
    check(engine->pageCount() == 3, "three image pages enumerated");
    for (int p = 1; p <= 3; ++p) {
        const QImage img = engine->renderPage(p, 1.0f, 1.0f, 0);
        check(img.width() == 120 && img.height() == 80,
              "page renders at expected dimensions");
    }
    return engine;
}

void verifyFullComicInfo(const QString& path, const char* label) {
    auto engine = openAndCheckPages(path, label);
    if (!engine || !engine->isOpen())
        return;

    check(engine->metadata(QStringLiteral("title")) == QStringLiteral("Sample Comic"),
          "metadata title maps to ComicInfo Title");
    check(engine->metadata(QStringLiteral("author")) == QStringLiteral("Ada Writer"),
          "metadata author maps to ComicInfo Writer");
    check(engine->metadata(QStringLiteral("subject")) == QStringLiteral("A test book"),
          "metadata subject maps to ComicInfo Summary");
    check(engine->metadata(QStringLiteral("keywords")) == QStringLiteral("test, comic"),
          "metadata keywords maps to ComicInfo Tags");
    check(engine->metadata(QStringLiteral("Series")) == QStringLiteral("Test Series"),
          "canonical ComicInfo element names work");
    check(engine->metadata(QStringLiteral("format")) == QStringLiteral("ComicInfo"),
          "format identifies ComicInfo metadata");
    check(engine->metadata(QStringLiteral("NoSuchField")).isEmpty(),
          "unknown metadata key returns empty");

    const QVector<OutlineItem> outline = engine->outline();
    check(outline.size() == 2, "two valid bookmarks exposed, invalid ones ignored");
    if (outline.size() == 2) {
        check(outline[0].title == QStringLiteral("Cover") &&
                  outline[0].pageNo == 1 && outline[0].resolved,
              "first bookmark maps to 1-based page 1");
        check(outline[1].title == QStringLiteral("Chapter 1") &&
                  outline[1].pageNo == 3 && outline[1].resolved,
              "second bookmark maps to 1-based page 3 (sorted in page order)");
    }

    // Real consumer path: sidebar activation navigates the controller.
    ViewerController controller;
    controller.setEngine(std::make_unique<ComicEngine>());
    if (!controller.openDocument(path)) {
        check(false, "controller opens comic archive");
        return;
    }
    FakeSidebarBackend backend;
    SidebarPresenter presenter;
    presenter.attach(&controller, &backend);
    presenter.reload();
    check(backend.m_titles.size() == 2, "sidebar lists two bookmark rows");
    const int idx = backend.m_titles.indexOf(QStringLiteral("Chapter 1"));
    check(idx >= 0, "sidebar exposes Chapter 1");
    if (idx >= 0) {
        presenter.onEntryActivated(backend.m_ids.at(idx));
        check(controller.currentPage() == 3,
              "activating Chapter 1 navigates to page 3");
    }
    controller.closeDocument();
    engine->close();
}

void verifyNoComicInfo(const QString& path, const char* label) {
    auto engine = openAndCheckPages(path, label);
    if (!engine || !engine->isOpen())
        return;
    check(engine->metadata(QStringLiteral("title")).isEmpty() &&
              engine->metadata(QStringLiteral("format")).isEmpty(),
          "no ComicInfo-derived metadata");
    check(engine->outline().isEmpty(), "no outline");
    engine->close();
}

void verifyNested(const QString& path, const char* label) {
    auto engine = openAndCheckPages(path, label);
    if (!engine || !engine->isOpen())
        return;
    check(engine->metadata(QStringLiteral("title")) == QStringLiteral("Nested Comic"),
          "nested uppercase COMICINFO.XML is read");
    const QVector<OutlineItem> outline = engine->outline();
    check(outline.size() == 1 && outline[0].title == QStringLiteral("Middle Page") &&
              outline[0].pageNo == 2 && outline[0].resolved,
          "nested bookmark maps to page 2");
    engine->close();
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QDir dir(argc >= 2 ? QString::fromLocal8Bit(argv[1])
                             : QStringLiteral("examples"));

    const QString cbz = dir.absoluteFilePath(QStringLiteral("comicinfo.cbz"));
    const QString cbr = dir.absoluteFilePath(QStringLiteral("comicinfo.cbr"));
    const QString cb7 = dir.absoluteFilePath(QStringLiteral("comicinfo.cb7"));
    const QString malformed =
        dir.absoluteFilePath(QStringLiteral("comicinfo-malformed.cbz"));
    const QString nested =
        dir.absoluteFilePath(QStringLiteral("comicinfo-nested.cbz"));
    const QString absent =
        dir.absoluteFilePath(QStringLiteral("no-comicinfo.cbz"));
    if (!QFile::exists(cbz) || !QFile::exists(cbr) || !QFile::exists(cb7) ||
        !QFile::exists(malformed) || !QFile::exists(nested) ||
        !QFile::exists(absent)) {
        std::printf("SKIP: ComicInfo fixtures not present; run "
                    "tools/generate_sample_comicinfo.py\n");
        return 0;
    }

    verifyFullComicInfo(cbz, "comicinfo.cbz");
    verifyFullComicInfo(cbr, "comicinfo.cbr (solid RAR4)");
    verifyFullComicInfo(cb7, "comicinfo.cb7");
    verifyNested(nested, "comicinfo-nested.cbz");
    verifyNoComicInfo(malformed, "comicinfo-malformed.cbz");
    verifyNoComicInfo(absent, "no-comicinfo.cbz");

    std::printf("RESULT: %s (%d failure(s))\n",
                g_failures == 0 ? "ALL PASS" : "FAIL", g_failures);
    return g_failures == 0 ? 0 : 1;
}
