#ifndef RASTERCODEC_H
#define RASTERCODEC_H

#include <QByteArray>
#include <QImage>
#include <QSize>

// WebP/AVIF decode support for the trimmed build (no Qt image plugins for
// either format, no MuPDF decoder). Both helpers decode the first frame of an
// animation; dimensions are available without converting pixels.
bool isWebpBytes(const QByteArray& bytes);
bool isAvifBytes(const QByteArray& bytes);
QSize webpImageSize(const QByteArray& bytes);
QSize avifImageSize(const QByteArray& bytes);
QImage decodeWebpImage(const QByteArray& bytes);
QImage decodeAvifImage(const QByteArray& bytes);

#endif // RASTERCODEC_H
