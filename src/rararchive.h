#ifndef RARARCHIVE_H
#define RARARCHIVE_H

#include <QByteArray>
#include <QString>
#include <QVector>

#include <memory>

// Thin read-only wrapper around the vendored unarr RAR4 decoder. It exposes
// header enumeration and in-memory extraction (including solid archives, where
// unarr restarts from the beginning for out-of-order entries). Callers must
// serialize access (ComicEngine holds its mutex); RarArchive is not thread-safe.
class RarArchive {
public:
    struct Entry {
        QString name;
        qint64 offset = 0; // archive header offset used by unarr
        qint64 size = 0;   // uncompressed size
    };

    RarArchive();
    ~RarArchive();
    RarArchive(const RarArchive&) = delete;
    RarArchive& operator=(const RarArchive&) = delete;

    // Opens a RAR4 archive (RAR5 is handled by libarchive). Returns false when
    // the file is not a readable RAR4 archive.
    bool open(const QString& path);
    void close();
    bool isOpen() const;
    bool isSolid() const;

    // Enumerates file entries in archive order. Returns false if header parsing
    // fails before the end-of-archive marker.
    bool entries(QVector<Entry>* out);

    // Reads a bounded prefix of an entry, optionally consuming and discarding
    // the rest of the entry (needed to advance the solid decompression state).
    bool readPrefix(const Entry& entry, qsizetype maxBytes, QByteArray* out,
                    bool consumeRemainder);

    // Extracts the complete entry bytes.
    bool readEntry(const Entry& entry, QByteArray* out);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

#endif // RARARCHIVE_H
