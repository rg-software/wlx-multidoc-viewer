// Headless WebP/AVIF harness (add-webp-avif-image-support).
//
// Usage: harness-modern-images [examples-dir]
//
// Verifies the shared raster codecs decode still/alpha/animated WebP and AVIF,
// that standalone images route to ImageEngine with correct dimensions and
// scale/rotation, that image-folder scanning includes both formats, and that
// corrupt files decline cleanly.

#include "document.h"
#include "imageengine.h"
#include "imagefolder.h"
#include "rastercodec.h"

#include <QColor>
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

QByteArray readFile(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

bool decodeFixture(const QString& path, bool webp, QSize expected) {
    const QByteArray bytes = readFile(path);
    check(!bytes.isEmpty(), "fixture bytes read");
    check(webp ? isWebpBytes(bytes) : isAvifBytes(bytes), "format signature detected");
    const QSize size = webp ? webpImageSize(bytes) : avifImageSize(bytes);
    check(size == expected, "header dimensions match");
    if (!webp && path.endsWith(QLatin1String("modern-still.avif"))) {
        // Bounded archive probes hand only a prefix to the size check; AVIF
        // header dimensions must be available without the full file.
        check(avifImageSize(bytes.left(280)) == expected,
              "AVIF header probe works on a truncated prefix");
    }
    const QImage image = webp ? decodeWebpImage(bytes) : decodeAvifImage(bytes);
    check(!image.isNull(), "decoder returns an image");
    check(image.size() == expected, "decoded dimensions match");
    if (!image.isNull() && image.width() > 4 && image.height() > 4) {
        check(image.pixelColor(2, 2) !=
                  image.pixelColor(image.width() / 2, image.height() / 2),
              "decoded pixels carry the test pattern");
    }
    return !image.isNull();
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QDir dir(argc >= 2 ? QString::fromLocal8Bit(argv[1])
                             : QStringLiteral("examples"));

    struct Fixture {
        const char* name;
        bool webp;
        QSize size;
    };
    const Fixture fixtures[] = {
        {"modern-still.webp", true, {37, 23}},
        {"modern-alpha.webp", true, {37, 23}},
        {"modern-animated.webp", true, {24, 20}},
        {"modern-still.avif", false, {35, 21}},
        {"modern-alpha.avif", false, {35, 21}},
        {"modern-animated.avif", false, {26, 22}},
    };

    bool missing = false;
    for (const Fixture& f : fixtures) {
        if (!QFile::exists(dir.absoluteFilePath(QString::fromLatin1(f.name))))
            missing = true;
    }
    if (missing) {
        std::printf("SKIP: modern image fixtures not present; run "
                    "tools/generate_sample_modern_images.py\n");
        return 0;
    }

    std::printf("== codecs ==\n");
    for (const Fixture& f : fixtures) {
        std::printf("-- %s\n", f.name);
        decodeFixture(dir.absoluteFilePath(QString::fromLatin1(f.name)), f.webp,
                      f.size);
    }

    // Alpha fixtures must actually carry an alpha channel.
    const QImage alphaWebp = decodeWebpImage(
        readFile(dir.absoluteFilePath(QStringLiteral("modern-alpha.webp"))));
    const QImage alphaAvif = decodeAvifImage(
        readFile(dir.absoluteFilePath(QStringLiteral("modern-alpha.avif"))));
    check(alphaWebp.hasAlphaChannel(), "WebP alpha channel preserved");
    check(alphaAvif.hasAlphaChannel(), "AVIF alpha channel preserved");

    // Corrupt payloads must decline without crashing.
    check(decodeWebpImage(QByteArrayLiteral("not a webp image")).isNull(),
          "corrupt WebP declined");
    check(decodeAvifImage(QByteArrayLiteral("not an avif image")).isNull(),
          "corrupt AVIF declined");

    std::printf("== standalone engine ==\n");
    for (const Fixture& f : fixtures) {
        const QString path = dir.absoluteFilePath(QString::fromLatin1(f.name));
        auto engine = createEngine(path);
        check(engine && dynamic_cast<ImageEngine*>(engine.get()) != nullptr,
              "standalone file routes to ImageEngine");
        if (!engine)
            continue;
        const bool opened = engine->open(path);
        check(opened, "standalone image opens");
        if (!opened)
            continue;
        check(engine->pageCount() == 1, "one page per file");
        const PageInfo info = engine->pageDimensions(1);
        check(info.width == f.size.width() && info.height == f.size.height(),
              "standalone dimensions match");
        const QImage scaled = engine->renderPage(1, 2.0f, 1.0f, 0);
        check(scaled.width() == f.size.width() * 2 &&
                  scaled.height() == f.size.height() * 2,
              "standalone render honors zoom");
        const QImage rotated = engine->renderPage(1, 1.0f, 1.0f, 90);
        check(rotated.width() == f.size.height() &&
                  rotated.height() == f.size.width(),
              "standalone render honors rotation");
        engine->close();
    }

    std::printf("== folder browsing and failures ==\n");
    QTemporaryDir temp;
    if (temp.isValid()) {
        const QString webp = temp.filePath("a.webp");
        const QString avif = temp.filePath("b.avif");
        check(QFile::copy(dir.absoluteFilePath(QStringLiteral("modern-still.webp")),
                          webp), "copy WebP for folder scan");
        check(QFile::copy(dir.absoluteFilePath(QStringLiteral("modern-still.avif")),
                          avif), "copy AVIF for folder scan");
        QFile notes(temp.filePath("notes.txt"));
        (void)notes.open(QIODevice::WriteOnly);
        notes.write("not an image\n");
        notes.close();

        ImageFolder folder;
        folder.scan(temp.path());
        check(folder.count() == 2, "folder scan counts WebP and AVIF");
        check(folder.contains(webp) && folder.contains(avif),
              "folder scan includes WebP and AVIF");

        const QString broken = temp.filePath("broken.webp");
        QFile bad(broken);
        (void)bad.open(QIODevice::WriteOnly);
        bad.write("not an image\n");
        bad.close();
        auto engine = createEngine(broken);
        check(engine && dynamic_cast<ImageEngine*>(engine.get()) != nullptr,
              "corrupt .webp still routes to ImageEngine");
        check(engine && !engine->open(broken), "corrupt .webp declines");
    }

    std::printf("RESULT: %s (%d failure(s))\n",
                g_failures == 0 ? "ALL PASS" : "FAIL", g_failures);
    return g_failures == 0 ? 0 : 1;
}
