#ifndef COMICENGINE_H
#define COMICENGINE_H

#include "comicinfo.h"
#include "document.h"
#include "rararchive.h"

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QVector>
#include <mutex>

struct archive;

// Comic book archive engine for CBZ (ZIP), CBR (RAR4 via unarr, RAR5 via
// libarchive), and CB7 (7-Zip) containers. Pages are the image entries inside
// the archive in natural order; each page is decoded by the shared comic image
// layer (Qt first, MuPDF fallback) into a bitmap. Optional ComicInfo.xml
// provides book metadata and bookmark-based outline navigation; there is no
// text layer.
class ComicEngine : public DocumentEngine {
public:
    ComicEngine() = default;
    ~ComicEngine() override;

    bool open(const QString& path) override;
    void close() override;
    bool isOpen() const override;

    int pageCount() const override;
    QImage renderPage(int page, float zoom, float dpiScale = 1.0f, int rotation = 0) override;
    QString extractText(int page) override;
    QString metadata(const QString& key) const override;
    QVector<OutlineItem> outline() const override;
    PageInfo pageDimensions(int page) const override;

    // Diagnostic/test hook: number of page images fully decoded so far.
    static int decodedPageCount();
    static void resetDecodedPageCount();

private:
    // Callers must hold m_mutex; helpers below assume it.
    void dropArchive();
    QByteArray extractEntry(const QString& name) const;
    QImage renderPageLocked(int page, float zoom, float dpiScale, int rotation) const;

    bool m_valid = false;
    bool m_useRar4 = false;
    QVector<QString> m_pages;
    mutable QHash<int, PageInfo> m_dimCache;
    comicinfo::Data m_comicInfo;
    QByteArray m_comicInfoXml;
    int m_comicInfoDepth = -1;
    QString m_path;
    mutable RarArchive m_rar;
    QHash<QString, RarArchive::Entry> m_rarEntries;

    mutable std::mutex m_mutex;
};

#endif // COMICENGINE_H
