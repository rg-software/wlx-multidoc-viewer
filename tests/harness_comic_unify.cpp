// Headless cross-container comic harness (unify-comic-archive-engine).
//
// Usage: harness-comic-unify [examples-dir]
//
// Opens the same page set (PNG, EXIF-oriented JPEG, TIFF, PNM, JP2) packed in
// .cbz/.cbr/.cb7 and verifies:
//   - all three suffixes route to ComicEngine (and .zip stays Fb2ZipEngine);
//   - page count, natural order, header-probed dimensions, and rendered
//     pixels match across containers, including formats Qt cannot decode
//     (TIFF/JP2 through the MuPDF fallback);
//   - opening + pageDimensions() does not fully decode page images.

#include "comicengine.h"
#include "document.h"
#include "fb2zipengine.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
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

quint64 imageHash(const QImage& image) {
    if (image.isNull())
        return 0;
    const QImage rgb = image.convertToFormat(QImage::Format_RGB888);
    quint64 hash = 1469598103934665603ULL;
    for (int y = 0; y < rgb.height(); ++y) {
        const uchar* line = rgb.constScanLine(y);
        for (int x = 0; x < rgb.width() * 3; ++x) {
            hash ^= line[x];
            hash *= 1099511628211ULL;
        }
    }
    return hash;
}

struct PageSample {
    QSize dimensions;
    quint64 hash = 0;
};

QVector<PageSample> measureContainer(const QString& path) {
    QVector<PageSample> samples;
    ComicEngine::resetDecodedPageCount();
    auto engine = createEngine(path);
    check(engine && dynamic_cast<ComicEngine*>(engine.get()) != nullptr,
          "container routes to ComicEngine");
    if (!engine)
        return samples;
    const bool opened = engine->open(path);
    check(opened, "container opens");
    if (!opened)
        return samples;

    const int pages = engine->pageCount();
    check(pages == 7, "seven pages enumerated");
    for (int page = 1; page <= pages; ++page) {
        const PageInfo info = engine->pageDimensions(page);
        check(info.width > 0 && info.height > 0,
              "page has header-probed dimensions");
    }
    check(ComicEngine::decodedPageCount() == 0,
          "open + pageDimensions does not fully decode pages");

    for (int page = 1; page <= pages; ++page) {
        const QImage image = engine->renderPage(page, 1.0f, 1.0f, 0);
        check(!image.isNull(), "page renders");
        const PageInfo info = engine->pageDimensions(page);
        check(image.width() == info.width && image.height() == info.height,
              "rendered size matches probed dimensions");
        samples.append({QSize(image.width(), image.height()), imageHash(image)});
    }
    engine->close();
    return samples;
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QDir dir(argc >= 2 ? QString::fromLocal8Bit(argv[1])
                             : QStringLiteral("examples"));

    const QString cbz = dir.absoluteFilePath(QStringLiteral("comic-unify.cbz"));
    const QString cbr = dir.absoluteFilePath(QStringLiteral("comic-unify.cbr"));
    const QString cb7 = dir.absoluteFilePath(QStringLiteral("comic-unify.cb7"));
    if (!QFile::exists(cbz) || !QFile::exists(cbr) || !QFile::exists(cb7)) {
        std::printf("SKIP: comic-unify fixtures not present; run "
                    "tools/generate_sample_comic_unify.py\n");
        return 0;
    }

    std::printf("== CBZ ==\n");
    const QVector<PageSample> zipPages = measureContainer(cbz);
    std::printf("== CBR ==\n");
    const QVector<PageSample> rarPages = measureContainer(cbr);
    std::printf("== CB7 ==\n");
    const QVector<PageSample> sevenPages = measureContainer(cb7);

    check(zipPages.size() == 7 && rarPages.size() == 7 &&
              sevenPages.size() == 7,
          "all containers expose the same page count");
    const QSize expected[] = {{120, 80}, {90, 160}, {100, 70}, {110, 60},
                              {80, 120}, {96, 64}, {72, 108}};
    for (int i = 0; i < zipPages.size(); ++i) {
        check(zipPages[i].dimensions == rarPages[i].dimensions &&
                  zipPages[i].dimensions == sevenPages[i].dimensions,
              "dimensions match across containers");
        check(zipPages[i].dimensions == expected[i],
              "natural page order and EXIF orientation dimensions");
        check(zipPages[i].hash == rarPages[i].hash &&
                  zipPages[i].hash == sevenPages[i].hash,
              "rendered pixels match across containers");
    }

    // .zip must stay on the FB2-in-zip probe (which declines image-only zips),
    // not be claimed as a comic.
    QTemporaryDir temp;
    if (temp.isValid()) {
        const QString zipPath = temp.filePath("images.zip");
        check(QFile::copy(cbz, zipPath), "copy comic zip to .zip");
        auto engine = createEngine(zipPath);
        check(engine && dynamic_cast<Fb2ZipEngine*>(engine.get()) != nullptr,
              ".zip still routes to Fb2ZipEngine");
    }

    std::printf("RESULT: %s (%d failure(s))\n",
                g_failures == 0 ? "ALL PASS" : "FAIL", g_failures);
    return g_failures == 0 ? 0 : 1;
}
