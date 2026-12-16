// Headless solid-RAR4 harness (add-solid-rar-support).
//
// Usage: harness-solid-rar [examples-dir]
//
// Verifies unarr-backed RAR4 handling through the dispatcher:
//   - solid-rar4.cbr opens all pages despite solid compression;
//   - non-solid-rar4.cbr yields the same page dimensions/pixels;
//   - open + pageDimensions() perform no image pixel decodes;
//   - a Unicode directory path opens;
//   - corrupt RAR4 still declines cleanly.

#include "comicengine.h"
#include "document.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>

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

struct Result {
    QVector<QSize> sizes;
    QVector<quint64> hashes;
    bool ok = false;
};

Result inspect(const QString& path) {
    Result result;
    ComicEngine::resetDecodedPageCount();
    auto engine = createEngine(path);
    check(engine && dynamic_cast<ComicEngine*>(engine.get()) != nullptr,
          "RAR4 routes to ComicEngine");
    if (!engine)
        return result;
    const bool opened = engine->open(path);
    check(opened, "archive opens");
    if (!opened)
        return result;
    const int pages = engine->pageCount();
    check(pages == 3, "three pages enumerated");
    for (int p = 1; p <= pages; ++p) {
        const PageInfo info = engine->pageDimensions(p);
        check(info.width > 0 && info.height > 0, "page dimensions available");
        result.sizes.append(QSize(info.width, info.height));
    }
    check(ComicEngine::decodedPageCount() == 0,
          "open + pageDimensions does not decode page pixels");
    for (int p = 1; p <= pages; ++p) {
        const QImage image = engine->renderPage(p, 1.0f, 1.0f, 0);
        check(!image.isNull(), "page renders");
        result.hashes.append(imageHash(image));
    }
    // Random-access/restart path: request page 1 again after later pages.
    const QImage first = engine->renderPage(1, 1.0f, 1.0f, 0);
    check(!first.isNull() && imageHash(first) == result.hashes.value(0),
          "first page renders again after later pages");
    engine->close();
    result.ok = true;
    return result;
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QDir dir(argc >= 2 ? QString::fromLocal8Bit(argv[1])
                             : QStringLiteral("examples"));

    const QString solid = dir.absoluteFilePath(QStringLiteral("solid-rar4.cbr"));
    const QString nonSolid = dir.absoluteFilePath(
        QStringLiteral("non-solid-rar4.cbr"));
    const QString corrupt = dir.absoluteFilePath(
        QStringLiteral("corrupt-comic.cbr"));
    for (const QString& path : {solid, nonSolid, corrupt}) {
        if (!QFile::exists(path)) {
            std::printf("SKIP: fixture not present (%s)\n",
                        qUtf8Printable(path));
            return 0;
        }
    }

    std::printf("== solid RAR4 ==\n");
    const Result solidResult = inspect(solid);
    const QSize expected[] = {{90, 60}, {110, 70}, {80, 100}};
    check(solidResult.sizes.size() == 3, "solid pages measured");
    for (int i = 0; i < solidResult.sizes.size() && i < 3; ++i)
        check(solidResult.sizes[i] == expected[i], "expected page dimensions");

    std::printf("== non-solid RAR4 ==\n");
    const Result normalResult = inspect(nonSolid);
    check(solidResult.ok && normalResult.ok, "both RAR4 variants open");
    check(solidResult.sizes == normalResult.sizes,
          "dimensions match between solid and non-solid");
    check(solidResult.hashes == normalResult.hashes,
          "rendered pixels match between solid and non-solid");

    std::printf("== Unicode path ==\n");
    QTemporaryDir temp;
    if (temp.isValid()) {
        const QString unicodeDir = temp.filePath(
            QString::fromUtf8("\xD0\xA1\xD0\xB5\xD1\x80\xD0\xB8\xD0\xB9"
                              "\xD0\xBD\xD1\x8B\xD0\xB5 \xD0\xB8\xD0\xB7"
                              "\xD0\xB4\xD0\xB0\xD0\xBD\xD0\xB8\xD1\x8F"));
        check(QDir().mkpath(unicodeDir), "create Unicode directory");
        const QString copied = QDir(unicodeDir).filePath(
            QStringLiteral("solid-rar4.cbr"));
        check(QFile::copy(solid, copied), "copy fixture to Unicode path");
        const Result unicodeResult = inspect(copied);
        check(unicodeResult.ok && unicodeResult.hashes == solidResult.hashes,
              "solid archive renders from Unicode path");
    }

    std::printf("== corrupt RAR4 ==\n");
    {
        auto engine = createEngine(corrupt);
        const bool opened = engine && engine->open(corrupt);
        check(!opened, "corrupt/solid-unsupported RAR4 declines");
        check(!opened && engine && engine->pageCount() == 0,
              "declined archive exposes zero pages");
    }

    std::printf("RESULT: %s (%d failure(s))\n",
                g_failures == 0 ? "ALL PASS" : "FAIL", g_failures);
    return g_failures == 0 ? 0 : 1;
}
