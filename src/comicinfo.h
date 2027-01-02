#ifndef COMICINFO_H
#define COMICINFO_H

#include "document.h"

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QXmlStreamReader>

#include <algorithm>

// Tolerant ComicInfo.xml reader for comic archives (CBZ/CBR/CB7).
//
// ComicInfo.xml is an optional metadata sidecar inside a comic archive. Only
// book-level scalar elements and <Pages><Page Image="..." Bookmark="..."/>
// bookmarks are consumed; everything else is ignored. Parsing never throws and
// always fails soft to empty data so an archive with broken ComicInfo still
// opens as an ordinary image reel.
namespace comicinfo {

struct Data {
    // Canonical (lowercase) ComicInfo element name -> trimmed text.
    QHash<QString, QString> fields;
    // Bookmarks mapped to 1-based page numbers, sorted in page order.
    QVector<OutlineItem> outline;
    bool present = false;
};

// Bounded read cap for ComicInfo.xml in open(); larger entries are truncated
// (which causes XML parse failure -> fail-soft, no metadata).
inline constexpr qsizetype kMaxXmlBytes = 1024 * 1024;
inline constexpr int kMaxFieldChars = 4096;
inline constexpr int kMaxBookmarks = 4096;

inline bool isComicInfoEntry(const QString& path) {
    const int sep = std::max(path.lastIndexOf('/'), path.lastIndexOf('\\'));
    const QString base = path.mid(sep + 1);
    return base.compare(QStringLiteral("comicinfo.xml"), Qt::CaseInsensitive) == 0;
}

// Shallow entries (root ComicInfo.xml) win over nested duplicates; among
// equal-depth entries the first one encountered wins.
inline int pathDepth(const QString& path) {
    int depth = 0;
    for (QChar c : path) {
        if (c == '/' || c == '\\')
            ++depth;
    }
    return depth;
}

inline Data parse(const QByteArray& xml, int pageCount) {
    Data out;
    if (xml.isEmpty() || pageCount <= 0)
        return out;

    QXmlStreamReader reader(xml);
    bool rootSeen = false;
    bool inPages = false;
    int depth = 0;
    QVector<OutlineItem> bookmarks;

    while (!reader.atEnd()) {
        const QXmlStreamReader::TokenType token = reader.readNext();
        if (token == QXmlStreamReader::StartElement) {
            ++depth;
            const QString name = reader.name().toString();
            if (!rootSeen) {
                if (name.compare(QStringLiteral("ComicInfo"), Qt::CaseInsensitive) != 0) {
                    reader.raiseError(QStringLiteral("not ComicInfo.xml"));
                    break;
                }
                rootSeen = true;
                continue;
            }
            if (depth == 2 &&
                name.compare(QStringLiteral("Pages"), Qt::CaseInsensitive) == 0) {
                inPages = true;
                continue;
            }
            if (inPages && depth == 3 &&
                name.compare(QStringLiteral("Page"), Qt::CaseInsensitive) == 0) {
                const QString imageAttr =
                    reader.attributes().value(QStringLiteral("Image")).toString();
                bool ok = false;
                const int imageIndex = imageAttr.trimmed().toInt(&ok);
                const QString title =
                    reader.attributes().value(QStringLiteral("Bookmark")).toString().trimmed();
                if (ok && imageIndex >= 0 && imageIndex < pageCount && !title.isEmpty() &&
                    bookmarks.size() < kMaxBookmarks) {
                    OutlineItem item;
                    item.title = title.left(kMaxFieldChars);
                    item.pageNo = imageIndex + 1; // ComicInfo Image is 0-based.
                    item.resolved = true;
                    bookmarks.append(item);
                }
                continue;
            }
            if (depth == 2 && !inPages) {
                const QString text = reader.readElementText().trimmed();
                --depth; // readElementText() consumes the element's EndElement.
                if (!text.isEmpty()) {
                    const QString key = name.toLower();
                    if (!out.fields.contains(key))
                        out.fields.insert(key, text.left(kMaxFieldChars));
                }
            }
        } else if (token == QXmlStreamReader::EndElement) {
            --depth;
            if (depth == 1 &&
                reader.name().compare(QStringLiteral("Pages"), Qt::CaseInsensitive) == 0)
                inPages = false;
        }
    }

    if (reader.hasError() || !rootSeen)
        return {};

    std::stable_sort(bookmarks.begin(), bookmarks.end(),
                     [](const OutlineItem& a, const OutlineItem& b) {
                         return a.pageNo < b.pageNo;
                     });
    out.outline = std::move(bookmarks);
    out.present = true;
    return out;
}

// Maps a metadata key to a ComicInfo field. Accepts both MuPDF-style lowercase
// aliases (title/author/subject/keywords) and canonical ComicInfo element names
// (case-insensitive). Returns empty when the field is absent.
inline QString metadata(const Data& data, const QString& key) {
    if (!data.present)
        return {};
    const QString k = key.trimmed().toLower();
    if (k == QStringLiteral("format"))
        return QStringLiteral("ComicInfo");

    QString field = k;
    if (k == QStringLiteral("author"))
        field = QStringLiteral("writer");
    else if (k == QStringLiteral("subject"))
        field = QStringLiteral("summary");
    else if (k == QStringLiteral("keywords"))
        field = QStringLiteral("tags");
    else if (k == QStringLiteral("language"))
        field = QStringLiteral("languageiso");

    return data.fields.value(field);
}

} // namespace comicinfo

#endif // COMICINFO_H
