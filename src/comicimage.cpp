#include "comicimage.h"
#include "mupdfcontext.h"
#include "rastercodec.h"

#include <mupdf/fitz.h>

#include <QBuffer>
#include <QDebug>
#include <QImageIOHandler>
#include <QImageReader>
#include <QTransform>

#include <algorithm>

namespace {

const char* const kComicImageExtensions[] = {
    "avif", "bmp", "gif", "hdp", "ico", "j2k", "jb2", "jbig2", "jp2",
    "jpeg", "jpg", "jpx", "jxr", "pam", "pbm", "pgm", "pkm", "png",
    "pnm", "ppm", "tif", "tiff", "wdp", "webp", nullptr
};

bool isRotatedTransformation(QImageIOHandler::Transformations t) {
    return t == QImageIOHandler::TransformationRotate90 ||
           t == QImageIOHandler::TransformationRotate270 ||
           t == QImageIOHandler::TransformationMirrorAndRotate90 ||
           t == QImageIOHandler::TransformationFlipAndRotate90;
}

QSize qtProbeSize(const QByteArray& bytes) {
    QBuffer buffer(const_cast<QByteArray*>(&bytes));
    if (!buffer.open(QIODevice::ReadOnly))
        return {};
    QImageReader reader(&buffer);
    reader.setAutoTransform(true);
    if (!reader.canRead())
        return {};
    QSize size = reader.size();
    if (!size.isValid() || size.isEmpty())
        return {};
    if (isRotatedTransformation(reader.transformation()))
        size.transpose();
    return size;
}

QImage qtDecode(const QByteArray& bytes) {
    QBuffer buffer(const_cast<QByteArray*>(&bytes));
    if (!buffer.open(QIODevice::ReadOnly))
        return {};
    QImageReader reader(&buffer);
    reader.setAutoTransform(true);
    if (!reader.canRead())
        return {};
    return reader.read();
}

QSize mupdfProbeSize(const QByteArray& bytes) {
    std::lock_guard<std::mutex> lock(sharedMuPdfMutex());
    fz_context* ctx = sharedMuPdfContext();
    if (!ctx || bytes.isEmpty())
        return {};

    fz_buffer* buffer = nullptr;
    fz_image* image = nullptr;
    QSize size;

    fz_try(ctx) {
        buffer = fz_new_buffer_from_copied_data(
            ctx, reinterpret_cast<const unsigned char*>(bytes.constData()),
            static_cast<size_t>(bytes.size()));
        image = fz_new_image_from_buffer(ctx, buffer);
        if (image && image->w > 0 && image->h > 0) {
            int w = image->w;
            int h = image->h;
            const uint8_t orientation = fz_image_orientation(ctx, image);
            if (orientation != 0 && (orientation & 1) == 0)
                std::swap(w, h);
            size = QSize(w, h);
        }
    }
    fz_always(ctx) {
        if (image)
            fz_drop_image(ctx, image);
        if (buffer)
            fz_drop_buffer(ctx, buffer);
    }
    fz_catch(ctx) {
        size = QSize();
    }
    return size;
}

QImage applyOrientation(QImage image, uint8_t orientation) {
    switch (orientation) {
    case 2: // 90 degrees ccw
        return image.transformed(QTransform().rotate(-90));
    case 3: // 180 degrees
        return image.transformed(QTransform().rotate(180));
    case 4: // 270 degrees ccw
        return image.transformed(QTransform().rotate(90));
    case 5: // flip on X
        return image.mirrored(true, false);
    case 6: // flip on X, then rotate ccw by 90 degrees
        return image.mirrored(true, false).transformed(QTransform().rotate(-90));
    case 7: // flip on X, then rotate ccw by 180 degrees
        return image.mirrored(false, true);
    case 8: // flip on X, then rotate ccw by 270 degrees
        return image.mirrored(true, false).transformed(QTransform().rotate(90));
    default:
        return image;
    }
}

QImage mupdfDecode(const QByteArray& bytes) {
    std::lock_guard<std::mutex> lock(sharedMuPdfMutex());
    fz_context* ctx = sharedMuPdfContext();
    if (!ctx || bytes.isEmpty())
        return {};

    fz_buffer* buffer = nullptr;
    fz_image* image = nullptr;
    fz_pixmap* pixmap = nullptr;
    fz_pixmap* rgb = nullptr;
    QImage result;
    uint8_t orientation = 0;
    fz_var(orientation);

    fz_try(ctx) {
        buffer = fz_new_buffer_from_copied_data(
            ctx, reinterpret_cast<const unsigned char*>(bytes.constData()),
            static_cast<size_t>(bytes.size()));
        image = fz_new_image_from_buffer(ctx, buffer);
        orientation = fz_image_orientation(ctx, image);
        pixmap = fz_get_pixmap_from_image(ctx, image, nullptr, nullptr,
                                          nullptr, nullptr);
        if (pixmap) {
            rgb = fz_convert_pixmap(ctx, pixmap, fz_device_rgb(ctx), nullptr,
                                    nullptr, fz_default_color_params, 0);
            if (rgb && rgb->w > 0 && rgb->h > 0 && rgb->samples) {
                QImage img(rgb->samples, rgb->w, rgb->h, rgb->stride,
                           QImage::Format_RGB888);
                result = img.copy();
            }
        }
    }
    fz_always(ctx) {
        if (rgb)
            fz_drop_pixmap(ctx, rgb);
        if (pixmap)
            fz_drop_pixmap(ctx, pixmap);
        if (image)
            fz_drop_image(ctx, image);
        if (buffer)
            fz_drop_buffer(ctx, buffer);
    }
    fz_catch(ctx) {
        result = QImage();
    }

    if (!result.isNull() && orientation >= 2 && orientation <= 8)
        result = applyOrientation(result, orientation);
    return result;
}

} // namespace

bool isComicImageEntry(const QString& name) {
    const int dot = name.lastIndexOf(QLatin1Char('.'));
    if (dot < 0 || dot + 1 >= name.size())
        return false;
    const QString suffix = name.mid(dot + 1);
    for (const char* const* ext = kComicImageExtensions; *ext; ++ext) {
        if (suffix.compare(QLatin1String(*ext), Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

QSize probeComicImageSize(const QByteArray& bytes) {
    if (bytes.isEmpty())
        return {};
    const QSize qtSize = qtProbeSize(bytes);
    if (qtSize.isValid() && !qtSize.isEmpty())
        return qtSize;
    if (isWebpBytes(bytes))
        return webpImageSize(bytes);
    if (isAvifBytes(bytes))
        return avifImageSize(bytes);
    return mupdfProbeSize(bytes);
}

QImage decodeComicImage(const QByteArray& bytes) {
    if (bytes.isEmpty())
        return {};
    QImage image = qtDecode(bytes);
    if (image.isNull() && isWebpBytes(bytes))
        image = decodeWebpImage(bytes);
    if (image.isNull() && isAvifBytes(bytes))
        image = decodeAvifImage(bytes);
    if (image.isNull())
        image = mupdfDecode(bytes);
    if (image.isNull())
        return {};
    return image.convertToFormat(QImage::Format_RGB888);
}
