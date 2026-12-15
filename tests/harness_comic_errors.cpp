// Headless regression harness for comic archive fatal-enumeration handling.
//
// Usage: harness-comic-errors [examples-dir]
//
// Verifies that an archive which yields a valid first image entry and then a
// failed/fatal header read (corrupt-comic.cbr: synthetic RAR4 solid header) is
// declined as a whole instead of opening with a partial one-page document,
// while a normal comic archive still opens with its full page count.

#include "document.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <cstdio>
#include <memory>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what);
    if (!ok)
        ++g_failures;
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QDir dir(argc >= 2 ? QString::fromLocal8Bit(argv[1])
                             : QStringLiteral("examples"));

    const QString corrupt = dir.absoluteFilePath(QStringLiteral("corrupt-comic.cbr"));
    check(QFileInfo::exists(corrupt), "corrupt-comic.cbr fixture exists");
    if (QFileInfo::exists(corrupt)) {
        auto engine = createEngine(corrupt);
        const bool opened = engine && engine->open(corrupt);
        std::printf("OPEN %s: %s pages=%d\n", qUtf8Printable(corrupt),
                    opened ? "yes" : "NO",
                    opened ? engine->pageCount() : 0);
        check(!opened, "fatal archive enumeration declines the open");
        check(!opened && engine && engine->pageCount() == 0,
              "declined archive exposes zero pages");
    }

    const QString valid = dir.absoluteFilePath(QStringLiteral("sample.cbz"));
    check(QFileInfo::exists(valid), "sample.cbz fixture exists");
    if (QFileInfo::exists(valid)) {
        auto engine = createEngine(valid);
        const bool opened = engine && engine->open(valid);
        std::printf("OPEN %s: %s pages=%d\n", qUtf8Printable(valid),
                    opened ? "yes" : "NO",
                    opened ? engine->pageCount() : 0);
        check(opened, "valid sample archive still opens");
        check(opened && engine->pageCount() > 0,
              "valid sample archive keeps its full page count");
    }

    std::printf("RESULT: %s\n", g_failures == 0 ? "PASS" : "FAIL");
    return g_failures == 0 ? 0 : 1;
}
