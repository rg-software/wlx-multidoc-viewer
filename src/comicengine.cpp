#include "comicengine.h"
#include "comicimage.h"
#include "naturalsort.h"

#include <archive.h>
#include <archive_entry.h>

#include <QDir>
#include <QFile>
#include <QImage>
#include <QTransform>
#include <QDebug>

#include <algorithm>
#include <atomic>

namespace {

std::atomic<int> g_decodedPageCount{0};

// Enough bytes for the image headers MuPDF/Qt need to report dimensions;
// JPEG SOF markers after large EXIF blocks are the practical worst case.
constexpr qsizetype kProbePrefixBytes = 256 * 1024;

// Reads a bounded entry prefix and probes its dimensions without decoding the
// full image. The caller skips any remaining payload afterwards.
QSize probeEntryPrefix(struct archive* ar) {
    QByteArray prefix;
    const void* block = nullptr;
    size_t size = 0;
    la_int64_t offset = 0;
    while (prefix.size() < kProbePrefixBytes) {
        const int r = ::archive_read_data_block(ar, &block, &size, &offset);
        if (r == ARCHIVE_EOF)
            break;
        if (r < ARCHIVE_OK)
            return {};
        if (size == 0)
            continue;
        const qsizetype take = std::min<qsizetype>(
            kProbePrefixBytes - prefix.size(),
            static_cast<qsizetype>(size));
        prefix.append(static_cast<const char*>(block), take);
        const QSize dims = probeComicImageSize(prefix);
        if (dims.isValid() && !dims.isEmpty())
            return dims;
        if (take < static_cast<qsizetype>(size))
            break;
    }
    if (prefix.isEmpty())
        return {};
    return probeComicImageSize(prefix);
}

// Reads at most kMaxXmlBytes from the current libarchive entry without
// decoding any images. The caller still skips the remaining payload.
QByteArray readComicInfoPrefix(struct archive* ar) {
    QByteArray xml;
    const void* block = nullptr;
    size_t size = 0;
    la_int64_t offset = 0;
    while (xml.size() < comicinfo::kMaxXmlBytes) {
        const int r = ::archive_read_data_block(ar, &block, &size, &offset);
        if (r == ARCHIVE_EOF || r < ARCHIVE_OK)
            break;
        if (size == 0)
            continue;
        const qsizetype take = std::min<qsizetype>(
            comicinfo::kMaxXmlBytes - xml.size(),
            static_cast<qsizetype>(size));
        xml.append(static_cast<const char*>(block), take);
        if (take < static_cast<qsizetype>(size))
            break;
    }
    return xml;
}

// Prefer a root ComicInfo.xml over nested duplicates; equal depth keeps the
// first entry encountered during the single enumeration pass.
void captureComicInfo(const QString& name, const QByteArray& bytes,
                      QByteArray& xml, int& depth) {
    if (bytes.isEmpty())
        return;
    const int d = comicinfo::pathDepth(name);
    if (depth < 0 || d < depth) {
        xml = bytes;
        depth = d;
    }
}

} // namespace

ComicEngine::~ComicEngine() {
    close();
}

bool ComicEngine::open(const QString& path) {
    std::lock_guard<std::mutex> lock(m_mutex);
    dropArchive();

    if (!QFile::exists(path)) {
        qWarning() << "ComicEngine: file does not exist:" << path;
        return false;
    }
    m_path = path;

    // RAR4 (including solid) goes through the vendored unarr decoder; RAR5,
    // ZIP, and 7-Zip remain on libarchive below.
    if (m_rar.open(path)) {
        m_useRar4 = true;
        QVector<RarArchive::Entry> allEntries;
        if (!m_rar.entries(&allEntries)) {
            qWarning() << "ComicEngine: RAR4 header enumeration failed for" << path;
            dropArchive();
            return false;
        }
        QHash<QString, PageInfo> probedDims;
        const bool solid = m_rar.isSolid();
        for (const RarArchive::Entry& e : allEntries) {
            if (comicinfo::isComicInfoEntry(e.name)) {
                QByteArray xml;
                // Solid streams require the remainder to be consumed so the
                // shared decompression window stays valid.
                if (m_rar.readPrefix(e, comicinfo::kMaxXmlBytes, &xml, solid))
                    captureComicInfo(e.name, xml, m_comicInfoXml, m_comicInfoDepth);
                continue;
            }
            if (!isComicImageEntry(e.name)) {
                // Solid streams require every preceding entry to be consumed
                // so the shared decompression window stays valid.
                if (solid)
                    m_rar.readPrefix(e, 0, nullptr, true);
                continue;
            }
            m_pages.append(e.name);
            m_rarEntries.insert(e.name, e);
            QByteArray prefix;
            const bool ok = solid
                ? m_rar.readPrefix(e, kProbePrefixBytes, &prefix, true)
                : m_rar.readPrefix(e, kProbePrefixBytes, &prefix, false);
            if (ok) {
                const QSize dims = probeComicImageSize(prefix);
                if (dims.isValid() && !dims.isEmpty()) {
                    PageInfo info;
                    info.width = dims.width();
                    info.height = dims.height();
                    probedDims.insert(e.name, info);
                }
            }
        }
        if (m_pages.size() > 1) {
            std::sort(m_pages.begin(), m_pages.end(),
                      [](const QString& a, const QString& b) {
                          return naturalCompare(a, b) < 0;
                      });
        }
        for (int i = 0; i < m_pages.size(); ++i) {
            const auto it = probedDims.constFind(m_pages.at(i));
            if (it != probedDims.cend())
                m_dimCache.insert(i + 1, it.value());
        }
        m_comicInfo = comicinfo::parse(m_comicInfoXml, m_pages.size());
        m_comicInfoXml.clear();
        m_comicInfoDepth = -1;
        m_valid = true;
        qDebug() << "ComicEngine:" << m_pages.size() << "RAR4 image pages for" << path;
        return true;
    }

    // Probe pass: enumerate image entries, skipping payload data. The archive
    // is forward-only, so renders reopen it per entry (same trade-off as the
    // CHM engine's per-page document).
    struct archive* ar = ::archive_read_new();
    if (!ar) {
        qWarning() << "ComicEngine: failed to create libarchive reader";
        return false;
    }
    ::archive_read_support_filter_all(ar);
    ::archive_read_support_format_all(ar);

    int r =
#ifdef _WIN32
        ::archive_read_open_filename_w(ar, reinterpret_cast<const wchar_t*>(path.utf16()), 0);
#else
        ::archive_read_open_filename(ar, QFile::encodeName(path).constData(), 0);
#endif
    if (r != ARCHIVE_OK) {
        const char* err = ::archive_error_string(ar);
        qWarning() << "ComicEngine: cannot open" << path << "-"
                   << (err ? err : "unknown error")
                   << "(errno" << ::archive_errno(ar) << ")";
        ::archive_read_free(ar);
        return false;
    }

    bool readable = false;
    QHash<QString, PageInfo> probedDims;
    struct archive_entry* entry = nullptr;
    for (;;) {
        r = ::archive_read_next_header(ar, &entry);
        if (r == ARCHIVE_EOF) {
            readable = true;
            break;
        }
        if (r < ARCHIVE_WARN) {
            // ARCHIVE_FAILED/ARCHIVE_FATAL: decline the whole archive instead
            // of showing a partial page list (e.g. RAR4 solid stream error).
            const char* err = ::archive_error_string(ar);
            qWarning() << "ComicEngine: archive enumeration failed for" << path
                       << "-" << (err ? err : "unknown error")
                       << "(errno" << ::archive_errno(ar) << ")";
            break;
        }
        if (r == ARCHIVE_WARN) {
            const char* warn = ::archive_error_string(ar);
            qWarning() << "ComicEngine: archive warning for" << path << "-"
                       << (warn ? warn : "unknown warning");
        }
        if (::archive_entry_filetype(entry) == AE_IFDIR) {
            ::archive_read_data_skip(ar);
            continue;
        }
        const char* pn = ::archive_entry_pathname_utf8(entry);
        if (!pn)
            pn = ::archive_entry_pathname(entry);
        if (pn) {
            const QString name = QString::fromUtf8(pn);
            if (comicinfo::isComicInfoEntry(name)) {
                captureComicInfo(name, readComicInfoPrefix(ar),
                                 m_comicInfoXml, m_comicInfoDepth);
            } else if (isComicImageEntry(name)) {
                m_pages.append(name);
                const QSize dims = probeEntryPrefix(ar);
                if (dims.isValid() && !dims.isEmpty()) {
                    PageInfo info;
                    info.width = dims.width();
                    info.height = dims.height();
                    probedDims.insert(name, info);
                }
            }
        }
        ::archive_read_data_skip(ar);
    }
    ::archive_read_free(ar);

    if (!readable) {
        dropArchive();
        return false;
    }

    if (m_pages.size() > 1) {
        std::sort(m_pages.begin(), m_pages.end(),
                  [](const QString& a, const QString& b) {
                      return naturalCompare(a, b) < 0;
                  });
    }

    // Cache header-only dimensions after natural sorting assigns final page
    // numbers; pageDimensions() falls back to a decode only for probe misses.
    for (int i = 0; i < m_pages.size(); ++i) {
        const auto it = probedDims.constFind(m_pages.at(i));
        if (it != probedDims.cend())
            m_dimCache.insert(i + 1, it.value());
    }

    m_comicInfo = comicinfo::parse(m_comicInfoXml, m_pages.size());
    m_comicInfoXml.clear();
    m_comicInfoDepth = -1;
    m_valid = true;
    qDebug() << "ComicEngine:" << m_pages.size() << "image pages for" << path;
    return true;
}

void ComicEngine::dropArchive() {
    m_valid = false;
    m_useRar4 = false;
    m_pages.clear();
    m_dimCache.clear();
    m_comicInfo = {};
    m_comicInfoXml.clear();
    m_comicInfoDepth = -1;
    m_path.clear();
    m_rarEntries.clear();
    m_rar.close();
}

void ComicEngine::close() {
    std::lock_guard<std::mutex> lock(m_mutex);
    dropArchive();
}

bool ComicEngine::isOpen() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_valid;
}

int ComicEngine::pageCount() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_pages.size();
}

int ComicEngine::decodedPageCount() {
    return g_decodedPageCount.load(std::memory_order_relaxed);
}

void ComicEngine::resetDecodedPageCount() {
    g_decodedPageCount.store(0, std::memory_order_relaxed);
}

QByteArray ComicEngine::extractEntry(const QString& name) const {
    if (m_useRar4) {
        const auto it = m_rarEntries.constFind(name);
        if (it == m_rarEntries.cend())
            return {};
        QByteArray data;
        if (!m_rar.readEntry(it.value(), &data)) {
            qWarning() << "ComicEngine: failed to extract RAR4 entry" << name;
            return {};
        }
        return data;
    }

    struct archive* ar = ::archive_read_new();
    if (!ar)
        return {};
    ::archive_read_support_filter_all(ar);
    ::archive_read_support_format_all(ar);

    QByteArray data;
#ifdef _WIN32
    int r = ::archive_read_open_filename_w(
        ar, reinterpret_cast<const wchar_t*>(m_path.utf16()), 0);
#else
    int r = ::archive_read_open_filename(ar, QFile::encodeName(m_path).constData(), 0);
#endif
    if (r != ARCHIVE_OK) {
        ::archive_read_free(ar);
        return {};
    }

    struct archive_entry* entry = nullptr;
    while (::archive_read_next_header(ar, &entry) == ARCHIVE_OK) {
        const char* pn = ::archive_entry_pathname_utf8(entry);
        if (!pn)
            pn = ::archive_entry_pathname(entry);
        if (pn && name == QString::fromUtf8(pn)) {
            const void* block = nullptr;
            size_t size = 0;
            la_int64_t offset = 0;
            while (true) {
                r = ::archive_read_data_block(ar, &block, &size, &offset);
                if (r == ARCHIVE_EOF)
                    break;
                if (r < ARCHIVE_OK) {
                    data.clear();
                    break;
                }
                data.append(static_cast<const char*>(block), static_cast<int>(size));
            }
            break;
        }
        ::archive_read_data_skip(ar);
    }
    ::archive_read_free(ar);
    return data;
}

QImage ComicEngine::renderPage(int page, float zoom, float dpiScale, int rotation) {
    std::lock_guard<std::mutex> lock(m_mutex);
    return renderPageLocked(page, zoom, dpiScale, rotation);
}

QImage ComicEngine::renderPageLocked(int page, float zoom, float dpiScale, int rotation) const {
    if (!m_valid || page < 1 || page > m_pages.size())
        return {};

    const QByteArray bytes = extractEntry(m_pages.at(page - 1));
    QImage img = decodeComicImage(bytes);
    if (img.isNull()) {
        qWarning() << "ComicEngine: cannot decode" << m_pages.at(page - 1);
        return {};
    }
    g_decodedPageCount.fetch_add(1, std::memory_order_relaxed);

    const float scale = zoom * dpiScale;
    if (scale != 1.0f) {
        img = img.scaled(qMax(1, qRound(img.width() * scale)),
                         qMax(1, qRound(img.height() * scale)),
                         Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    if (rotation) {
        QTransform t;
        t.translate(img.width() / 2.0, img.height() / 2.0);
        t.rotate(rotation);
        t.translate(-img.width() / 2.0, -img.height() / 2.0);
        img = img.transformed(t, Qt::SmoothTransformation);
    }
    return img;
}

QString ComicEngine::extractText(int page) {
    Q_UNUSED(page)
    return {};
}

QString ComicEngine::metadata(const QString& key) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return comicinfo::metadata(m_comicInfo, key);
}

QVector<OutlineItem> ComicEngine::outline() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_comicInfo.outline;
}

PageInfo ComicEngine::pageDimensions(int page) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_valid || page < 1 || page > m_pages.size())
        return {};

    auto it = m_dimCache.constFind(page);
    if (it != m_dimCache.cend())
        return it.value();

    PageInfo info;
    const QImage img = renderPageLocked(page, 1.0f, 1.0f, 0);
    if (!img.isNull()) {
        info.width = img.width();
        info.height = img.height();
        m_dimCache.insert(page, info);
    }
    return info;
}
