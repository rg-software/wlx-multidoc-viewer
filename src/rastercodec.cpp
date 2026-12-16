#include "rastercodec.h"

#include <avif/avif.h>
#include <webp/decode.h>
#include <webp/demux.h>

#include <QTransform>

#include <algorithm>
#include <cstring>

namespace {

QImage webpFirstFrame(const QByteArray& bytes) {
    if (!isWebpBytes(bytes))
        return {};

    WebPBitstreamFeatures features;
    if (WebPGetFeatures(reinterpret_cast<const uint8_t*>(bytes.constData()),
                        static_cast<size_t>(bytes.size()), &features) != VP8_STATUS_OK)
        return {};

    if (features.has_animation) {
        WebPAnimDecoderOptions options;
        if (!WebPAnimDecoderOptionsInit(&options))
            return {};
        options.color_mode = MODE_RGBA;
        const WebPData data{
            reinterpret_cast<const uint8_t*>(bytes.constData()),
            static_cast<size_t>(bytes.size())};
        WebPAnimDecoder* decoder = WebPAnimDecoderNew(&data, &options);
        if (!decoder)
            return {};
        QImage image;
        uint8_t* pixels = nullptr;
        int timestamp = 0;
        if (WebPAnimDecoderGetNext(decoder, &pixels, &timestamp) && pixels) {
            WebPAnimInfo info;
            if (WebPAnimDecoderGetInfo(decoder, &info) && info.canvas_width > 0 &&
                info.canvas_height > 0) {
                image = QImage(pixels, static_cast<int>(info.canvas_width),
                               static_cast<int>(info.canvas_height),
                               static_cast<int>(info.canvas_width) * 4,
                               QImage::Format_RGBA8888)
                            .copy();
            }
        }
        WebPAnimDecoderDelete(decoder);
        return image;
    }

    int width = 0;
    int height = 0;
    uint8_t* pixels = WebPDecodeRGBA(
        reinterpret_cast<const uint8_t*>(bytes.constData()),
        static_cast<size_t>(bytes.size()), &width, &height);
    if (!pixels || width <= 0 || height <= 0) {
        WebPFree(pixels);
        return {};
    }
    const QImage image(pixels, width, height, width * 4, QImage::Format_RGBA8888);
    QImage copy = image.copy();
    WebPFree(pixels);
    return copy;
}

QImage applyAvifTransforms(QImage image, const avifImage* source) {
    if (!source)
        return image;
    const uint32_t flags = source->transformFlags;
    if ((flags & AVIF_TRANSFORM_IROT) != 0) {
        switch (source->irot.angle & 3u) {
        case 1: // 90 degrees anti-clockwise
            image = image.transformed(QTransform().rotate(-90));
            break;
        case 2:
            image = image.transformed(QTransform().rotate(180));
            break;
        case 3:
            image = image.transformed(QTransform().rotate(90));
            break;
        default:
            break;
        }
    }
    if ((flags & AVIF_TRANSFORM_IMIR) != 0) {
        if (source->imir.axis == 0)
            image = image.mirrored(false, true);
        else
            image = image.mirrored(true, false);
    }
    return image;
}

avifDecoder* parseAvif(const QByteArray& bytes) {
    if (!isAvifBytes(bytes))
        return nullptr;
    avifDecoder* decoder = avifDecoderCreate();
    if (!decoder)
        return nullptr;
    if (avifDecoderSetIOMemory(decoder,
                               reinterpret_cast<const uint8_t*>(bytes.constData()),
                               static_cast<size_t>(bytes.size())) != AVIF_RESULT_OK ||
        avifDecoderParse(decoder) != AVIF_RESULT_OK) {
        avifDecoderDestroy(decoder);
        return nullptr;
    }
    return decoder;
}

} // namespace

bool isWebpBytes(const QByteArray& bytes) {
    return bytes.size() >= 12 && std::memcmp(bytes.constData(), "RIFF", 4) == 0 &&
           std::memcmp(bytes.constData() + 8, "WEBP", 4) == 0;
}

bool isAvifBytes(const QByteArray& bytes) {
    if (bytes.size() < 12 || std::memcmp(bytes.constData() + 4, "ftyp", 4) != 0)
        return false;
    const char* brand = bytes.constData() + 8;
    return std::memcmp(brand, "avif", 4) == 0 || std::memcmp(brand, "avis", 4) == 0;
}

QSize webpImageSize(const QByteArray& bytes) {
    WebPBitstreamFeatures features;
    if (!isWebpBytes(bytes) ||
        WebPGetFeatures(reinterpret_cast<const uint8_t*>(bytes.constData()),
                        static_cast<size_t>(bytes.size()), &features) != VP8_STATUS_OK)
        return {};
    if (features.width <= 0 || features.height <= 0)
        return {};
    return QSize(features.width, features.height);
}

QSize avifImageSize(const QByteArray& bytes) {
    avifDecoder* decoder = parseAvif(bytes);
    if (!decoder)
        return {};
    QSize size;
    if (decoder->image && decoder->image->width > 0 && decoder->image->height > 0) {
        int width = static_cast<int>(decoder->image->width);
        int height = static_cast<int>(decoder->image->height);
        if ((decoder->image->transformFlags & AVIF_TRANSFORM_IROT) != 0 &&
            (decoder->image->irot.angle & 1u) != 0)
            std::swap(width, height);
        size = QSize(width, height);
    }
    avifDecoderDestroy(decoder);
    return size;
}

QImage decodeWebpImage(const QByteArray& bytes) {
    return webpFirstFrame(bytes);
}

QImage decodeAvifImage(const QByteArray& bytes) {
    avifDecoder* decoder = parseAvif(bytes);
    if (!decoder)
        return {};
    QImage result;
    if (avifDecoderNextImage(decoder) == AVIF_RESULT_OK && decoder->image) {
        const avifImage* image = decoder->image;
        avifRGBImage rgb;
        avifRGBImageSetDefaults(&rgb, image);
        rgb.format = AVIF_RGB_FORMAT_RGBA;
        rgb.depth = 8;
        rgb.ignoreAlpha = 0;
        if (avifRGBImageAllocatePixels(&rgb) == AVIF_RESULT_OK &&
            avifImageYUVToRGB(image, &rgb) == AVIF_RESULT_OK && rgb.pixels &&
            rgb.width > 0 && rgb.height > 0) {
            QImage converted(static_cast<int>(rgb.width), static_cast<int>(rgb.height),
                             QImage::Format_RGBA8888);
            for (uint32_t y = 0; y < rgb.height; ++y) {
                std::memcpy(converted.scanLine(static_cast<int>(y)),
                            rgb.pixels + y * rgb.rowBytes,
                            static_cast<size_t>(rgb.width) * 4);
            }
            result = applyAvifTransforms(converted, image);
        }
        avifRGBImageFreePixels(&rgb);
    }
    avifDecoderDestroy(decoder);
    return result;
}
