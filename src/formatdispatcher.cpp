#include "document.h"
#include "mupdfengine.h"
#include "djvuengine.h"
#include "chmengine.h"
#include "comicengine.h"
#include "imageengine.h"
#include "fb2zipengine.h"

#include <QFileInfo>
#include <QDebug>

// Raster image suffixes handled by ImageEngine. WebP/AVIF use the shared
// libwebp/libavif decoders; the other formats use Qt's QImageReader. TIFF is a
// document handled by the default MuPDF engine, so it intentionally falls
// through below.
bool isRasterSuffix(const QString& suffix) {
    return suffix == "jpg" || suffix == "jpeg" || suffix == "png" ||
           suffix == "gif" || suffix == "bmp" || suffix == "ico" ||
           suffix == "webp" || suffix == "avif";
}

std::unique_ptr<DocumentEngine> createEngine(const QString& path) {
    QString suffix = QFileInfo(path).suffix().toLower();

    if (suffix == "djvu" || suffix == "djv") {
        qDebug() << "createEngine: DjVu engine for" << path;
        return std::make_unique<DjVuEngine>();
    }

    if (suffix == "chm") {
        qDebug() << "createEngine: CHM engine for" << path;
        return std::make_unique<ChmEngine>();
    }

    if (suffix == "cbz" || suffix == "cbr" || suffix == "cb7") {
        // All comic containers use one engine/decoder. CBZ is handled here
        // rather than by MuPDF's CBZ handler so the same image format has the
        // same behavior in ZIP, RAR, and 7-Zip archives.
        qDebug() << "createEngine: Comic engine for" << path;
        return std::make_unique<ComicEngine>();
    }

    if (suffix == "zip" || suffix == "fb2z") {
        // .fb2.zip / .fb2z: claim only archives that actually contain
        // FictionBook. Any other archive must DECLINE (Fb2ZipEngine::open ->
        // false -> ListLoad returns 0) so the host hands the file to the next
        // plugin. Never fall through to MuPdfEngine for zips: MuPDF's CBZ
        // handler also registers the "zip" extension and would silently open
        // every zip as a comic (or an empty comic) instead of declining.
        qDebug() << "createEngine: FB2-zip engine for" << path;
        return std::make_unique<Fb2ZipEngine>();
    }

    if (isRasterSuffix(suffix)) {
        qDebug() << "createEngine: Image engine for" << path;
        return std::make_unique<ImageEngine>();
    }

    qDebug() << "createEngine: MuPDF engine for" << path;
    return std::make_unique<MuPdfEngine>();
}
