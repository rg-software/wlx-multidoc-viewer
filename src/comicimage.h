#ifndef COMICIMAGE_H
#define COMICIMAGE_H

#include <QByteArray>
#include <QImage>
#include <QSize>
#include <QString>

// Container-independent comic page image support. The roster is the union of
// MuPDF's CBZ image extensions and Qt's ICO support; the decoder uses Qt for
// formats it can read and MuPDF's image decoder as the fallback for the rest
// (TIFF, JPEG 2000, JBIG2, PNM, JXR, ...). Sizes are probed from image headers
// without rendering the full image.
bool isComicImageEntry(const QString& name);

// Returns the display dimensions of the image bytes, accounting for EXIF
// orientation; empty on an unrecognized/undecodable image.
QSize probeComicImageSize(const QByteArray& bytes);

// Decodes the image bytes to an RGB888 QImage (first frame for animated
// formats); empty on failure.
QImage decodeComicImage(const QByteArray& bytes);

#endif // COMICIMAGE_H
