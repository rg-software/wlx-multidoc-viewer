#include "rararchive.h"

#include "unarr.h"

#include <QFile>
#include <QDebug>

#include <algorithm>
#include <cstdint>

static constexpr size_t kChunkBytes = 64 * 1024;

struct RarArchive::Impl {
    ar_stream* stream = nullptr;
    ar_archive* archive = nullptr;
    bool solid = false;

    ~Impl() { close(); }

    void close() {
        if (archive) {
            ar_close_archive(archive);
            archive = nullptr;
        }
        if (stream) {
            ar_close(stream);
            stream = nullptr;
        }
        solid = false;
    }

    bool open(const QString& path) {
        close();
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            return false;
        const QByteArray header = file.read(13);
        file.close();
        static const QByteArray kRar4Magic("Rar!\x1a\x07\x00", 7);
        if (header.size() < 13 || header.left(7) != kRar4Magic)
            return false;
        const uint16_t flags = static_cast<uint16_t>(
            static_cast<unsigned char>(header.at(10)) |
            (static_cast<uint16_t>(static_cast<unsigned char>(header.at(11))) << 8));
        solid = (flags & 0x0008u) != 0; // MHD_SOLID

#ifdef _WIN32
        stream = ar_open_file_w(reinterpret_cast<const wchar_t*>(path.utf16()));
#else
        const QByteArray local = QFile::encodeName(path);
        stream = ar_open_file(local.constData());
#endif
        if (!stream)
            return false;
        archive = ar_open_rar_archive(stream);
        if (!archive) {
            ar_close(stream);
            stream = nullptr;
            return false;
        }
        return true;
    }
};

RarArchive::RarArchive() : m_impl(std::make_unique<Impl>()) {}

RarArchive::~RarArchive() = default;

bool RarArchive::open(const QString& path) {
    return m_impl->open(path);
}

void RarArchive::close() {
    m_impl->close();
}

bool RarArchive::isOpen() const {
    return m_impl->archive != nullptr;
}

bool RarArchive::isSolid() const {
    return m_impl->solid;
}

bool RarArchive::entries(QVector<Entry>* out) {
    if (out)
        out->clear();
    if (!m_impl->archive)
        return false;
    if (!ar_parse_entry_at(m_impl->archive, 0))
        return ar_at_eof(m_impl->archive);
    do {
        const char* rawName = ar_entry_get_name(m_impl->archive);
        if (rawName && *rawName) {
            Entry e;
            e.name = QString::fromUtf8(rawName);
            e.offset = static_cast<qint64>(ar_entry_get_offset(m_impl->archive));
            e.size = static_cast<qint64>(ar_entry_get_size(m_impl->archive));
            if (out)
                out->append(e);
        }
    } while (ar_parse_entry(m_impl->archive));
    return ar_at_eof(m_impl->archive);
}

bool RarArchive::readPrefix(const Entry& entry, qsizetype maxBytes,
                            QByteArray* out, bool consumeRemainder) {
    if (!m_impl->archive)
        return false;
    if (!ar_parse_entry_at(m_impl->archive, entry.offset))
        return false;
    const size_t total = ar_entry_get_size(m_impl->archive);
    const size_t wanted = maxBytes > 0
        ? std::min<size_t>(total, static_cast<size_t>(maxBytes))
        : 0;
    if (out) {
        out->clear();
        out->reserve(static_cast<qsizetype>(wanted));
    }
    unsigned char chunk[kChunkBytes];
    size_t done = 0;
    while (done < wanted) {
        const size_t count = std::min(kChunkBytes, wanted - done);
        if (!ar_entry_uncompress(m_impl->archive, chunk, count)) {
            qWarning() << "RarArchive: failed to decode" << entry.name;
            return false;
        }
        if (out)
            out->append(reinterpret_cast<const char*>(chunk),
                        static_cast<qsizetype>(count));
        done += count;
    }
    if (consumeRemainder) {
        while (done < total) {
            const size_t count = std::min(kChunkBytes, total - done);
            if (!ar_entry_uncompress(m_impl->archive, chunk, count)) {
                qWarning() << "RarArchive: failed to advance solid entry" << entry.name;
                return false;
            }
            done += count;
        }
    }
    return true;
}

bool RarArchive::readEntry(const Entry& entry, QByteArray* out) {
    if (!out)
        return false;
    const qsizetype size = static_cast<qsizetype>(entry.size);
    return readPrefix(entry, size, out, false);
}
