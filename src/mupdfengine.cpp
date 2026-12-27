#include "mupdfengine.h"
#include "documenttheme.h"
#include "epubrepair.h"
#include "fb2repair.h"

#include <mupdf/pdf.h>
#include <archive.h>
#include <archive_entry.h>
#include <QImage>
#include <QTransform>
#include <QFile>
#include <QFileInfo>
#include <QDebug>
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

// Big-endian readers, per PalmDB/MOBI byte order.
uint16_t beU16(const unsigned char* p) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

uint32_t beU32(const unsigned char* p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

// Bounding rect of one fz_quad in page space (y-down, page dimensions from
// fz_bound_page), matching the convention used for word bboxes elsewhere.
QRectF quadRect(const fz_quad& q) {
    return QRectF(QPointF(q.ul.x, q.ul.y), QPointF(q.lr.x, q.lr.y)).normalized();
}

// Extract a page's structured text. The ACCURATE_BBOXES flag (MuPDF 1.25+)
// computes char quads from the individual glyphs instead of the font-metric
// line boxes; older system libmupdf versions fall back to those looser quads,
// which are still correct geometry for word grouping and hit testing.
fz_stext_page* newStextPage(fz_context* ctx, fz_page* page) {
    fz_stext_options opts;
#ifdef MUPDF_HAVE_STEXT_ACCURATE_BBOXES
    opts.flags = FZ_STEXT_ACCURATE_BBOXES;
#else
    opts.flags = 0;
#endif
    return fz_new_stext_page_from_page(ctx, page, &opts);
}

// MuPDF 1.24 split fz_error into a richer enum (FZ_ERROR_SYSTEM/LIBRARY/
// ARGUMENT/LIMIT/UNSUPPORTED/FORMAT/...); older system libs only know the
// legacy codes. Map to the closest legacy values so the same call sites
// compile and behave everywhere.
#ifdef MUPDF_HAVE_FZ_ERROR_FORMAT
constexpr int kErrorFormat = FZ_ERROR_FORMAT;
constexpr int kErrorSystem = FZ_ERROR_SYSTEM;
constexpr int kErrorSyntax = FZ_ERROR_SYNTAX;
#else
constexpr int kErrorFormat = FZ_ERROR_SYNTAX;   // 1.23: format errors use SYNTAX
constexpr int kErrorSystem = FZ_ERROR_MEMORY;   // 1.23: fatal/OOM uses MEMORY
constexpr int kErrorSyntax = FZ_ERROR_SYNTAX;
#endif

// One page-space rect carrying its reading-order line index (for spacing).
struct SearchGlyph {
    QChar c;
    QRectF box;
    int line = 0;
};

// --------------------------------------------------------------- EPUB repair

struct EpubEntry {
    QByteArray name;
    QByteArray data;
    unsigned int filetype = AE_IFREG;
    unsigned int mode = 0;
    qint64 mtime = 0;
    long mtimeNsec = 0;
};

bool readEpubEntries(const QByteArray& input, std::vector<EpubEntry>* entries) {
    if (input.isEmpty())
        return false;
    struct archive* ar = ::archive_read_new();
    if (!ar)
        return false;
    ::archive_read_support_format_zip(ar);
    if (::archive_read_open_memory(ar, input.constData(),
                                   static_cast<size_t>(input.size())) != ARCHIVE_OK) {
        qWarning() << "EPUB repair: cannot read zip archive:"
                   << ::archive_error_string(ar);
        ::archive_read_free(ar);
        return false;
    }

    bool ok = true;
    struct archive_entry* ae = nullptr;
    for (;;) {
        int r = ::archive_read_next_header(ar, &ae);
        if (r == ARCHIVE_EOF)
            break;
        if (r != ARCHIVE_OK && r != ARCHIVE_WARN) {
            ok = false;
            break;
        }
        const char* pn = ::archive_entry_pathname_utf8(ae);
        if (!pn)
            pn = ::archive_entry_pathname(ae);
        if (!pn || !*pn) {
            ::archive_read_data_skip(ar);
            continue;
        }
        EpubEntry e;
        e.name = QByteArray(pn);
        e.filetype = static_cast<unsigned int>(::archive_entry_filetype(ae));
        if (e.filetype == 0)
            e.filetype = AE_IFREG;
        e.mode = static_cast<unsigned int>(::archive_entry_mode(ae));
        e.mtime = static_cast<qint64>(::archive_entry_mtime(ae));
        e.mtimeNsec = ::archive_entry_mtime_nsec(ae);
        if (e.filetype != AE_IFDIR) {
            const void* block = nullptr;
            size_t size = 0;
            la_int64_t offset = 0;
            for (;;) {
                r = ::archive_read_data_block(ar, &block, &size, &offset);
                if (r == ARCHIVE_EOF)
                    break;
                if (r < ARCHIVE_OK) {
                    ok = false;
                    break;
                }
                if (size > 0)
                    e.data.append(static_cast<const char*>(block),
                                  static_cast<qsizetype>(size));
            }
            if (!ok)
                break;
        }
        entries->push_back(std::move(e));
    }
    ::archive_read_close(ar);
    ::archive_read_free(ar);
    return ok && !entries->empty();
}

int epubZipOpenCb(struct archive*, void*) {
    return ARCHIVE_OK;
}

la_ssize_t epubZipWriteCb(struct archive*, void* client, const void* buffer,
                          size_t length) {
    auto* out = static_cast<QByteArray*>(client);
    out->append(static_cast<const char*>(buffer), static_cast<qsizetype>(length));
    return static_cast<la_ssize_t>(length);
}

int epubZipCloseCb(struct archive*, void*) {
    return ARCHIVE_OK;
}

bool writeEpubEntries(const std::vector<EpubEntry>& entries, QByteArray* output) {
    output->clear();
    struct archive* aw = ::archive_write_new();
    if (!aw)
        return false;
    bool ok = ::archive_write_set_format_zip(aw) == ARCHIVE_OK;
    // Options must be set before the archive enters the open/header state.
    if (ok && ::archive_write_set_format_option(aw, "zip", "compression",
                                                "deflate") < ARCHIVE_WARN)
        ok = false;
    if (ok && ::archive_write_open(aw, output, epubZipOpenCb, epubZipWriteCb,
                                   epubZipCloseCb) != ARCHIVE_OK)
        ok = false;
    if (!ok)
        qWarning() << "EPUB repair: cannot open zip writer:"
                   << ::archive_error_string(aw);

    for (size_t i = 0; ok && i < entries.size(); ++i) {
        const EpubEntry& fe = entries[i];
        const bool isDir = (fe.filetype == AE_IFDIR);
        struct archive_entry* ae = ::archive_entry_new();
        if (!ae) {
            ok = false;
            break;
        }
        ::archive_entry_set_pathname_utf8(ae, fe.name.constData());
        ::archive_entry_set_filetype(ae, isDir ? AE_IFDIR : AE_IFREG);
        if (fe.mode)
            ::archive_entry_set_perm(ae, fe.mode & 07777);
        ::archive_entry_set_mtime(ae, static_cast<time_t>(fe.mtime), fe.mtimeNsec);
        ::archive_entry_set_size(
            ae, isDir ? 0 : static_cast<la_int64_t>(fe.data.size()));
        if (::archive_write_header(aw, ae) != ARCHIVE_OK) {
            ok = false;
            ::archive_entry_free(ae);
            break;
        }
        if (!isDir && !fe.data.isEmpty()) {
            const la_ssize_t written = ::archive_write_data(
                aw, fe.data.constData(), static_cast<size_t>(fe.data.size()));
            if (written < 0 ||
                static_cast<la_int64_t>(written) !=
                    static_cast<la_int64_t>(fe.data.size()))
                ok = false;
        }
        ::archive_entry_free(ae);
    }

    if (!ok)
        qWarning() << "EPUB repair: failed writing zip archive:"
                   << ::archive_error_string(aw);
    int closeResult = ARCHIVE_OK;
    if (ok)
        closeResult = ::archive_write_close(aw);
    ::archive_write_free(aw);
    if (closeResult != ARCHIVE_OK)
        ok = false;
    if (!ok)
        output->clear();
    return ok;
}

QByteArray epubOpfPath(const std::vector<EpubEntry>& entries) {
    for (const EpubEntry& e : entries) {
        if (e.name.compare("META-INF/container.xml", Qt::CaseInsensitive) != 0)
            continue;
        const QString xml = QString::fromUtf8(e.data);
        const QRegularExpression re(QStringLiteral(
            "<rootfile\\b[^>]*\\bfull-path\\s*=\\s*(\"[^\"]*\"|'[^']*')"));
        const QRegularExpressionMatch match = re.match(xml);
        if (!match.hasMatch())
            return {};
        QString path = match.captured(1);
        if (path.size() >= 2 &&
            (path.startsWith(QLatin1Char('"')) || path.startsWith(QLatin1Char('\''))))
            path = path.mid(1, path.size() - 2);
        path = path.trimmed();
        path.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
        while (path.startsWith(QLatin1Char('/')))
            path.remove(0, 1);
        return path.toUtf8();
    }
    return {};
}

bool stripEpubTocRefsFromOpf(QByteArray* opfBytes) {
    if (!opfBytes)
        return false;
    const QString original = QString::fromUtf8(*opfBytes);
    QString xml = original;
    bool changed = false;

    const QRegularExpression spineRe(QStringLiteral("<spine\\b[^>]*>"));
    const QRegularExpression tocAttrRe(
        QStringLiteral("\\s+toc\\s*=\\s*(\"[^\"]*\"|'[^']*')"));
    QString rebuilt;
    qsizetype last = 0;
    auto spineIt = spineRe.globalMatch(xml);
    while (spineIt.hasNext()) {
        const QRegularExpressionMatch m = spineIt.next();
        rebuilt += xml.mid(last, m.capturedStart() - last);
        const QString tag = m.captured(0);
        QString stripped = tag;
        stripped.remove(tocAttrRe);
        if (stripped != tag)
            changed = true;
        rebuilt += stripped;
        last = m.capturedEnd();
    }
    rebuilt += xml.mid(last);
    xml = rebuilt;

    const QRegularExpression itemRe(QStringLiteral("<item\\b[^>]*>"));
    const QRegularExpression propsRe(QStringLiteral(
        "(\\s+)properties\\s*=\\s*(\"([^\"]*)\"|'([^']*)')"));
    rebuilt.clear();
    last = 0;
    auto itemIt = itemRe.globalMatch(xml);
    while (itemIt.hasNext()) {
        const QRegularExpressionMatch m = itemIt.next();
        rebuilt += xml.mid(last, m.capturedStart() - last);
        QString tag = m.captured(0);
        const QRegularExpressionMatch pm = propsRe.match(tag);
        if (pm.hasMatch()) {
            const QString quoted = pm.captured(2);
            const QChar quote = quoted.isEmpty() ? QLatin1Char('"') : quoted.at(0);
            const QString value = (quote == QLatin1Char('"')) ? pm.captured(3)
                                                               : pm.captured(4);
            QStringList tokens = value.split(QRegularExpression(QStringLiteral("\\s+")),
                                             Qt::SkipEmptyParts);
            if (tokens.contains(QStringLiteral("nav"))) {
                tokens.removeAll(QStringLiteral("nav"));
                QString replacement;
                if (!tokens.isEmpty()) {
                    replacement = pm.captured(1) + QStringLiteral("properties=") +
                                  quote + tokens.join(QLatin1Char(' ')) + quote;
                }
                tag.replace(pm.capturedStart(0), pm.capturedLength(0), replacement);
                changed = true;
            }
        }
        rebuilt += tag;
        last = m.capturedEnd();
    }
    rebuilt += xml.mid(last);

    if (!changed)
        return false;
    *opfBytes = rebuilt.toUtf8();
    return true;
}

} // namespace

// ---------------------------------------------------------------- FB2 repair

bool repairFb2Xml(const QByteArray& input, QByteArray* output) {
    if (!output)
        return false;
    output->clear();
    if (input.isEmpty())
        return false;

    bool changed = false;
    const char* d = input.constData();
    const qsizetype n = input.size();
    qsizetype copied = 0;
    qsizetype i = 0;

    while (i < n) {
        if (d[i] != '<') {
            ++i;
            continue;
        }
        if (i > copied)
            output->append(d + copied, i - copied);

        const qsizetype tagStart = i;
        ++i;
        if (i < n && (d[i] == '!' || d[i] == '?' || d[i] == '/')) {
            // Comment, CDATA, DOCTYPE, PI or end tag: copy verbatim.
            while (i < n && d[i] != '>')
                ++i;
            if (i < n)
                ++i;
            output->append(d + tagStart, i - tagStart);
            copied = i;
            continue;
        }

        // Locate the end of this start tag, skipping quoted attribute values.
        char quote = 0;
        while (i < n) {
            const char c = d[i];
            if (quote) {
                if (c == quote)
                    quote = 0;
            } else if (c == '"' || c == '\'') {
                quote = c;
            } else if (c == '>') {
                ++i;
                break;
            }
            ++i;
        }

        // Collapse duplicated '=' (including whitespace between them) only
        // outside quoted values, keeping every other byte verbatim.
        quote = 0;
        for (qsizetype j = tagStart; j < i;) {
            const char c = d[j];
            if (quote) {
                output->append(c);
                if (c == quote)
                    quote = 0;
                ++j;
                continue;
            }
            if (c == '"' || c == '\'') {
                quote = c;
                output->append(c);
                ++j;
                continue;
            }
            if (c == '=') {
                qsizetype k = j + 1;
                while (k < i && (d[k] == ' ' || d[k] == '\t' ||
                                 d[k] == '\r' || d[k] == '\n'))
                    ++k;
                if (k < i && d[k] == '=') {
                    output->append('=');
                    changed = true;
                    j = k + 1;
                    continue;
                }
            }
            output->append(c);
            ++j;
        }
        copied = i;
    }

    if (!changed) {
        output->clear();
        return false;
    }
    if (copied < n)
        output->append(d + copied, n - copied);
    return true;
}

bool stripEpubTocFromArchive(const QByteArray& input, QByteArray* output) {
    if (!output)
        return false;
    output->clear();
    std::vector<EpubEntry> entries;
    if (!readEpubEntries(input, &entries))
        return false;
    const QByteArray opfPath = epubOpfPath(entries);
    if (opfPath.isEmpty())
        return false;
    bool found = false;
    for (EpubEntry& e : entries) {
        if (e.name == opfPath) {
            found = true;
            stripEpubTocRefsFromOpf(&e.data);
            break;
        }
    }
    if (!found)
        return false;
    return writeEpubEntries(entries, output);
}

MuPdfEngine::MuPdfEngine() = default;

MuPdfEngine::~MuPdfEngine() {
    close();
}

bool MuPdfEngine::open(const QString& path) {
    std::lock_guard<std::mutex> lock(sharedMuPdfMutex());

    dropDocument();
    m_usedTolerantEpubRetry = false;

    if (!QFile::exists(path)) {
        qWarning() << "MuPdfEngine: file does not exist:" << path;
        return false;
    }

    if (!makeContext(path))
        return false;

    // Open via a FILE stream so names with CJK/Cyrillic work regardless of the
    // ANSI code page: on Windows use the wide-char API; elsewhere UTF-8.
    const QByteArray magic = path.toUtf8();
    const QString suffix = QFileInfo(path).suffix().toLower();
    const bool isMobi = (suffix == "mobi" || suffix == "prc");

    fz_stream* stm = nullptr;
    int failure = 0;
    fz_try(m_ctx) {
#ifdef _WIN32
        stm = fz_open_file_w(m_ctx, reinterpret_cast<const wchar_t*>(path.utf16()));
#else
        const QByteArray utf8 = path.toUtf8();
        stm = fz_open_file(m_ctx, utf8.constData());
#endif
        if (isMobi) {
            // Read the EXTH cover record only; the document itself is still
            // opened via the plain path below so muPDF's own section
            // page-breaks (mbp:pagebreak) are preserved byte-for-byte.
            m_bodyHasCover = tryOpenMobi(stm);
            fz_seek(m_ctx, stm, 0, SEEK_SET);
        }
        // Pass the path as the "magic" hint so format detection uses the
        // file extension (like fz_open_document did) instead of sniffing.
        m_doc = fz_open_document_with_stream(m_ctx, magic.constData(), stm);
    }
    fz_always(m_ctx) {
        // The document keeps its own stream reference; drop ours either way.
        if (stm)
            fz_drop_stream(m_ctx, stm);
    }
    fz_catch(m_ctx) {
        failure = fz_caught(m_ctx);
        qWarning() << "MuPdfEngine: fz_open_document failed for" << path;
        dropDocument();
    }

    if (failure != 0) {
        // Phase 2 for EPUB: MuPDF's strict XML parser rejects the whole book
        // when its TOC (NCX/nav) is malformed (throwing FZ_ERROR_SYNTAX from
        // fz_parse_xml; older MuPDF maps it to the legacy format code). On a
        // format/syntax error, retry with an in-memory copy whose OPF TOC
        // references are stripped, so spine content opens with an empty or
        // partial outline instead of failing.
        if (suffix != QLatin1String("epub") ||
            (failure != kErrorFormat && failure != kErrorSyntax))
            return false;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            qWarning() << "MuPdfEngine: cannot reread EPUB for tolerant retry:" << path;
            return false;
        }
        const QByteArray original = file.readAll();
        file.close();
        QByteArray stripped;
        if (!stripEpubTocFromArchive(original, &stripped)) {
            qWarning() << "MuPdfEngine: EPUB TOC-stripping retry not applicable for" << path;
            return false;
        }
        const bool retried = openBufferLocked(stripped, QStringLiteral("book.epub"));
        if (retried)
            m_usedTolerantEpubRetry = true;
        return retried;
    }

    int layoutFailure = 0;
    if (finishOpen(path, suffix, &layoutFailure))
        return true;

    // Phase 2 for FB2: MuPDF's FictionBook handler parses XML strictly
    // (try_xml=1, try_html5=0), so a typo such as l:href=="..." throws
    // FZ_ERROR_SYNTAX when the first layout/count parses the document. Retry
    // with an in-memory copy whose duplicated '=' attributes are repaired.
    if (suffix == QLatin1String("fb2") &&
        (layoutFailure == kErrorFormat || layoutFailure == kErrorSyntax)) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            qWarning() << "MuPdfEngine: cannot reread FB2 for tolerant retry:" << path;
            return false;
        }
        // Bound the in-memory repair copy (same 64 MB ceiling as Fb2ZipEngine).
        constexpr qint64 kMaxRepairBytes = 64 * 1024 * 1024;
        if (file.size() > kMaxRepairBytes) {
            qWarning() << "MuPdfEngine: FB2 too large for tolerant retry:" << path;
            return false;
        }
        const QByteArray original = file.readAll();
        file.close();
        return openFb2Repaired(original, QStringLiteral("book.fb2"));
    }
    return false;
}

bool MuPdfEngine::openBuffer(const QByteArray& data, const QString& magic) {
    std::lock_guard<std::mutex> lock(sharedMuPdfMutex());
    return openBufferLocked(data, magic);
}

bool MuPdfEngine::openBufferLocked(const QByteArray& data, const QString& magic) {
    dropDocument();

    if (data.isEmpty()) {
        qWarning() << "MuPdfEngine: empty document buffer for" << magic;
        return false;
    }

    if (!makeContext(magic))
        return false;

    // The magic is a virtual filename: its extension selects the MuPDF
    // handler (content sniffing still runs inside the handler), so it must
    // name the real content type — "book.fb2" picks the FictionBook handler
    // deterministically where "book.fb2.zip" would fall to the zip/CBZ one.
    const QByteArray magicUtf8 = magic.toUtf8();
    const QString suffix = QFileInfo(magic).suffix().toLower();

    fz_buffer* buf = nullptr;
    fz_stream* stm = nullptr;
    fz_try(m_ctx) {
        buf = fz_new_buffer_from_copied_data(
            m_ctx, reinterpret_cast<const unsigned char*>(data.constData()),
            static_cast<size_t>(data.size()));
        stm = fz_open_buffer(m_ctx, buf);
        m_doc = fz_open_document_with_stream(m_ctx, magicUtf8.constData(), stm);
    }
    fz_always(m_ctx) {
        // The document/stream keep their own references; drop ours either way.
        if (stm)
            fz_drop_stream(m_ctx, stm);
        if (buf)
            fz_drop_buffer(m_ctx, buf);
    }
    fz_catch(m_ctx) {
        qWarning() << "MuPdfEngine: fz_open_document failed for buffer" << magic;
        dropDocument();
        return false;
    }

    int layoutFailure = 0;
    if (finishOpen(magic, suffix, &layoutFailure))
        return true;

    // Same tolerant FB2 retry as the file path above, for FB2 extracted from
    // an archive (Fb2ZipEngine -> openBuffer).
    if (suffix == QLatin1String("fb2") &&
        (layoutFailure == kErrorFormat || layoutFailure == kErrorSyntax))
        return openFb2Repaired(data, magic);
    return false;
}

bool MuPdfEngine::openFb2Repaired(const QByteArray& original,
                                  const QString& magic) {
    QByteArray repaired;
    if (!repairFb2Xml(original, &repaired)) {
        qWarning() << "MuPdfEngine: FB2 repair not applicable for" << magic;
        return false;
    }
    if (!openBufferLocked(repaired, magic))
        return false;
    m_usedFb2Repair = true;
    return true;
}

bool MuPdfEngine::makeContext(const QString& source) {
    // Attach to the process-wide context: stock lcms2 refuses a second live
    // fz_context per process, so engines must share one (see mupdfcontext.h).
    m_ctx = sharedMuPdfContext();
    if (!m_ctx) {
        qWarning() << "MuPdfEngine: shared MuPDF context unavailable for" << source;
        return false;
    }
    return true;
}

bool MuPdfEngine::finishOpen(const QString& source, const QString& suffix,
                             int* layoutFailure) {
    if (layoutFailure)
        *layoutFailure = 0;
    m_isReflowable = (m_doc && fz_is_document_reflowable(m_ctx, m_doc)) != 0;

    // Lay out at the configured font size (em). The default (11) reproduces
    // muPDF's built-in layout, so an absent INI key is a no-op. The em sets
    // characters per line within the fixed A5 box, so it re-flows the document
    // and changes the page count — applied before the theme stylesheet and the
    // count below so all three agree on this layout.
    if (m_isReflowable) {
        fz_try(m_ctx) {
            fz_layout_document(m_ctx, m_doc, kReflowPageWidthPt, kReflowPageHeightPt,
                               static_cast<float>(viewer_settings::kReflowFontSize));
        }
        fz_catch(m_ctx) { /* keep muPDF's default layout */ }
    }

    // Theme reflowable bodies (EPUB/MOBI/HTML) from the active palette via an
    // internal stylesheet, applied per-document before layout. FB2 paints its
    // own opaque page background that the stylesheet cannot override, so it is
    // themed with the per-page duotone instead, as are fixed-layout documents.
    //
    // The stylesheet MUST be applied before fz_count_pages() below: counting
    // triggers the document's first layout/parse, and on MuPDF < 1.28
    // (fz_set_user_css, the path used by CHM and by older system libmupdf)
    // the CSS is only consulted at parse time. Applied afterwards, the first
    // page keeps the default (light) body background until a later re-layout
    // re-parses it — the "not themed until page change / mode switch" bug.
    const bool isFb2 = (suffix == "fb2");
    m_themePagesByDuotone = !m_isReflowable || isFb2;
    if (m_isReflowable && !isFb2) {
        const std::string css = documenttheme::reflowCss();
#ifdef MUPDF_HAVE_STYLE_DOCUMENT
        fz_try(m_ctx) { fz_style_document(m_ctx, m_doc, 0, css.c_str()); }
        fz_catch(m_ctx) { /* keep MuPDF's default stylesheet */ }
#else
        // MuPDF < 1.28 has no per-document fz_style_document; MuPDF's
        // context-level user CSS is the equivalent hook (what chmengine still
        // uses), applied before the document is first laid out.
        fz_try(m_ctx) { fz_set_user_css(m_ctx, css.c_str()); }
        fz_catch(m_ctx) { /* keep MuPDF's default stylesheet */ }
#endif
    }

    // Count AFTER styling. fz_style_document(publisher_css=0, css) switches the
    // document off the publisher CSS and marks the layout stale, so the next
    // fz_ensure_layout re-flows reflowable EPUB/MOBI/HTML — a different
    // pagination than MuPDF's pre-style (publisher-CSS) layout. Counting before
    // the style cached the pre-style count (e.g. 239 pages) while rendering and
    // the outline used the re-styled layout (e.g. 412), so the viewer stopped at
    // a non-final page. Counting here forces that final layout once, up front.
    bool counted = false;
    fz_try(m_ctx) {
        m_pageCount = fz_count_pages(m_ctx, m_doc);
        counted = true;
    }
    fz_catch(m_ctx) {
        if (layoutFailure)
            *layoutFailure = fz_caught(m_ctx);
        qWarning() << "MuPdfEngine: fz_count_pages failed for" << source
                   << "code" << fz_caught(m_ctx);
        m_pageCount = 0;
    }
    if (!counted) {
        dropDocument();
        return false;
    }

    if (m_bodyHasCover && m_pageCount > 0)
        ++m_pageCount; // public page 1 is the synthetic cover

    // Never hand a 0-page document to the viewer: ListLoad would return a blank
    // panel instead of letting the host try the next WLX plugin.
    if (m_pageCount <= 0) {
        qWarning() << "MuPdfEngine: document has no pages:" << source;
        dropDocument();
        return false;
    }
    return true;
}

bool MuPdfEngine::tryOpenMobi(fz_stream* file) {
    fz_buffer* mobi = nullptr;
    bool ok = false;

    fz_var(mobi);
    fz_var(ok);

    fz_try(m_ctx) {
        mobi = fz_read_all(m_ctx, file, 0);
        unsigned char* d = mobi->data;
        const size_t len = mobi->len;

        // PalmDB header: 32 (name) + 28 (attributes) + 8 (type/creator) +
        // 8 (internal) = 76, then uint16 record count, then record info
        // entries of {uint32 data offset, uint32 attrs/uid} each.
        if (len < 78 + 8)
            fz_throw(m_ctx, kErrorFormat, "MOBI: file too small");
        if (memcmp(d + 60, "BOOKMOBI", 8) != 0 && memcmp(d + 60, "TEXtREAd", 8) != 0)
            fz_throw(m_ctx, kErrorFormat, "MOBI: bad type/creator");
        const uint16_t nrec = beU16(d + 76);
        if (nrec < 1 || 78 + static_cast<size_t>(nrec) * 8 > len)
            fz_throw(m_ctx, kErrorFormat, "MOBI: bad record table");

        // Record offsets are strictly increasing and point inside the file
        // (mobi.c's invariants); append file size as a sentinel.
        const size_t dataStart = 78 + static_cast<size_t>(nrec) * 8;
        std::vector<size_t> recOff;
        recOff.reserve(nrec + 1);
        size_t prevOff = 0;
        for (uint16_t i = 0; i < nrec; ++i) {
            const size_t off = beU32(d + 78 + static_cast<size_t>(i) * 8);
            if (off < dataStart || off >= len || (i > 0 && off <= prevOff))
                fz_throw(m_ctx, kErrorFormat, "MOBI: record offset out of range");
            prevOff = off;
            recOff.push_back(off);
        }
        recOff.push_back(len);

        // Record 0 is the MOBI header: 16-byte PalmDOC prefix, then "MOBI",
        // then the header. "First Image Index" lives at header offset 0x5C,
        // EXTH presence flag (bit 0x40) at offset 0x70, the EXTH block right
        // after the header (at 16 + headerLength).
        const size_t hdr = recOff[0] + 16;
        if (hdr + 4 > len || memcmp(d + recOff[0] + 16, "MOBI", 4) != 0)
            fz_throw(m_ctx, kErrorFormat, "MOBI: no MOBI magic");
        const uint32_t hdrLen = beU32(d + hdr + 4);
        if (hdrLen < 0x74 || hdr + hdrLen + 12 > len)
            fz_throw(m_ctx, kErrorFormat, "MOBI: header too short");
        if (!(beU32(d + hdr + 0x70) & 0x40) || memcmp(d + hdr + hdrLen, "EXTH", 4) != 0)
            fz_throw(m_ctx, kErrorFormat, "MOBI: no EXTH block");
        const uint32_t exthCount = beU32(d + hdr + hdrLen + 8);

        // Walk EXTH records {uint32 type, uint32 size, data}; type 201 is the
        // cover record index relative to the first image record. The size field
        // INCLUDES the 8-byte type/size header, so the cursor advances by size.
        int64_t coverIndex = -1;
        size_t p = hdr + hdrLen + 12;
        for (uint32_t i = 0; i < exthCount && coverIndex < 0; ++i) {
            if (p + 8 > len)
                break;
            const uint32_t type = beU32(d + p);
            const uint32_t size = beU32(d + p + 4);
            if (p + 8 + size > len)
                break;
            if (type == 201 && size >= 4) {
                const int32_t rel = static_cast<int32_t>(beU32(d + p + 8));
                const int64_t idx = static_cast<int64_t>(beU32(d + hdr + 0x5C)) + rel;
                if (idx >= 0 && idx < nrec)
                    coverIndex = idx;
            }
            p += size;
        }
        if (coverIndex < 0)
            fz_throw(m_ctx, kErrorFormat, "MOBI: cover record index missing");

        const size_t cover = recOff[static_cast<size_t>(coverIndex)];
        const size_t coverSize = recOff[static_cast<size_t>(coverIndex) + 1] - cover;
        if (coverSize < 8 || cover + coverSize > len)
            fz_throw(m_ctx, kErrorFormat, "MOBI: cover record out of range");
        if (fz_recognize_image_format(m_ctx, d + cover) == FZ_IMAGE_UNKNOWN)
            fz_throw(m_ctx, kErrorFormat, "MOBI: cover record is not an image");

        // Decode the cover via Qt (same codec path the comic engine uses).
        const QImage coverImg = QImage::fromData(
            reinterpret_cast<const uchar*>(d + cover), static_cast<qsizetype>(coverSize));
        if (coverImg.isNull())
            fz_throw(m_ctx, kErrorFormat, "MOBI: cover record undecodable");

        m_coverImage = coverImg;
        m_bodyHasCover = true;
        ok = true;
    }
    fz_always(m_ctx) {
        if (mobi)
            fz_drop_buffer(m_ctx, mobi);
    }
    fz_catch(m_ctx) {
        // Swallow cover-extraction failures (wrong structure, no cover, bad
        // image): the engine opens the body via the plain MuPDF path unchanged.
        // Only fatal system errors (incl. out-of-memory) propagate.
        if (fz_caught(m_ctx) == kErrorSystem)
            fz_rethrow(m_ctx);
        m_bodyHasCover = false;
        m_coverImage = QImage();
        ok = false;
    }

    return ok;
}

void MuPdfEngine::dropDocument() {
    if (m_doc) {
        fz_drop_document(m_ctx, m_doc);
        m_doc = nullptr;
    }
    // The context is process-lifetime and shared: detach, never drop.
    m_ctx = nullptr;
    m_pageCount = 0;
    m_usedTolerantEpubRetry = false;
    m_usedFb2Repair = false;
    m_bodyHasCover = false;
    m_coverImage = QImage();
}

void MuPdfEngine::close() {
    std::lock_guard<std::mutex> lock(sharedMuPdfMutex());
    dropDocument();
}

bool MuPdfEngine::isOpen() const {
    std::lock_guard<std::mutex> lock(sharedMuPdfMutex());
    return m_doc != nullptr;
}

int MuPdfEngine::pageCount() const {
    std::lock_guard<std::mutex> lock(sharedMuPdfMutex());
    return m_pageCount;
}

QImage MuPdfEngine::renderPage(int page, float zoom, float dpiScale, int rotation) {
    std::lock_guard<std::mutex> lock(sharedMuPdfMutex());
    if (!m_ctx || !m_doc || page < 1 || page > m_pageCount)
        return {};

    // Synthetic cover page: render the stored cover image scaled to fill the
    // ENTIRE page (full-bleed contain, aspect preserved), centered. A book
    // cover is a full-page graphic — unlike body text it has no text-area
    // margins. Rotation is applied around the center like the body render.
    if (m_bodyHasCover && page == 1) {
        QImage base = m_coverImage;
        if (base.isNull())
            return {};

        int bodyW = 1, bodyH = 1;
        const PageInfo body = (m_pageCount > 1) ? pageDimensionsRaw(1) : PageInfo{};
        if (body.width > 0 && body.height > 0) {
            bodyW = body.width;
            bodyH = body.height;
        }
        const int tw = qMax(1, qRound(bodyW * zoom * dpiScale));
        const int th = qMax(1, qRound(bodyH * zoom * dpiScale));

        // Fit the cover inside the FULL page box preserving aspect (contain):
        // the cover spans as much of the page as its aspect allows, centered
        // horizontally and vertically.
        const double scale = qMin(static_cast<double>(tw) / base.width(),
                                  static_cast<double>(th) / base.height());
        const int dw = qMax(1, qRound(base.width() * scale));
        const int dh = qMax(1, qRound(base.height() * scale));
        QImage cover = base.scaled(dw, dh, Qt::KeepAspectRatio, Qt::SmoothTransformation);

        QImage canvas(tw, th, QImage::Format_RGB888);
        canvas.fill(Qt::white);
        const int ox = (tw - dw) / 2;
        const int oy = (th - dh) / 2;
        QImage src = cover.convertToFormat(QImage::Format_RGB888);
        for (int y = 0; y < dh; ++y) {
            if (oy + y < 0 || oy + y >= th)
                continue;
            std::memcpy(canvas.scanLine(oy + y) + ox * 3, src.scanLine(y),
                        static_cast<size_t>(dw) * 3);
        }

        if (rotation) {
            QTransform t;
            t.translate(tw / 2.0, th / 2.0);
            t.rotate(rotation);
            t.translate(-tw / 2.0, -th / 2.0);
            canvas = canvas.transformed(t, Qt::SmoothTransformation);
        }
        return canvas;
    }

    fz_page* fzpage = nullptr;
    fz_pixmap* pixmap = nullptr;
    QImage result;

    float effectiveZoom = zoom * dpiScale;

    fz_try(m_ctx) {
        fzpage = fz_load_page(m_ctx, m_doc, bodyPageIndex(page));

        fz_rect bounds = fz_bound_page(m_ctx, fzpage);
        fz_matrix ctm = fz_scale(effectiveZoom, effectiveZoom);
        if (rotation) {
            float cx = (bounds.x0 + bounds.x1) * 0.5f;
            float cy = (bounds.y0 + bounds.y1) * 0.5f;
            ctm = fz_concat(ctm, fz_translate(cx, cy));
            ctm = fz_concat(ctm, fz_rotate(static_cast<float>(rotation)));
            ctm = fz_concat(ctm, fz_translate(-cx, -cy));
        }

        pixmap = fz_new_pixmap_from_page(m_ctx, fzpage, ctm, fz_device_rgb(m_ctx), 0);

        if (pixmap && pixmap->w > 0 && pixmap->h > 0) {
            int w = pixmap->w;
            int h = pixmap->h;
            int stride = w * 3;

            QImage img(pixmap->samples, w, h, stride, QImage::Format_RGB888);
            result = img.copy();
        }
    }
    fz_always(m_ctx) {
        if (pixmap)
            fz_drop_pixmap(m_ctx, pixmap);
        if (fzpage)
            fz_drop_page(m_ctx, fzpage);
    }
    fz_catch(m_ctx) {
        return {};
    }

    // Fixed-layout pages, and reflowable formats whose background the stylesheet
    // cannot reach (FB2), are recolored per page when background-neutral.
    if (m_themePagesByDuotone)
        documenttheme::applyToRenderedPage(result);

    return result;
}

PageText MuPdfEngine::pageText(int page) {
    std::lock_guard<std::mutex> lock(sharedMuPdfMutex());
    if (!m_ctx || !m_doc || page < 1 || page > m_pageCount)
        return {};

    // The synthetic cover page carries no selectable text.
    if (m_bodyHasCover && page == 1)
        return {};

    fz_page* fzpage = nullptr;
    fz_stext_page* stext = nullptr;
    PageText result;

    fz_try(m_ctx) {
        fzpage = fz_load_page(m_ctx, m_doc, bodyPageIndex(page));

        stext = newStextPage(m_ctx, fzpage);

        int lineIndex = 0;
        for (fz_stext_block* block = stext->first_block; block; block = block->next) {
            if (block->type != FZ_STEXT_BLOCK_TEXT)
                continue;
            for (fz_stext_line* line = block->u.t.first_line; line; line = line->next) {
                // Group characters into words on whitespace, unioning each
                // char's quad into the current word's bbox.
                QString wordText;
                QRectF wordBox;
                bool building = false;
                bool lineHasChars = false;
                auto flushWord = [&]() {
                    if (!building)
                        return;
                    TextWord w;
                    w.text = wordText;
                    w.bbox = wordBox;
                    w.lineIndex = lineIndex;
                    result.words.append(w);
                    wordText.clear();
                    wordBox = QRectF();
                    building = false;
                };
                for (fz_stext_char* ch = line->first_char; ch; ch = ch->next) {
                    lineHasChars = true;
                    const QChar qc(ch->c);
                    if (qc.isSpace()) {
                        flushWord();
                        continue;
                    }
                    const fz_quad q = ch->quad;
                    // MuPDF quads are in page space (y-down), ul/lr opposite corners.
                    const QRectF r(QPointF(q.ul.x, q.ul.y), QPointF(q.lr.x, q.lr.y));
                    if (!building) {
                        wordBox = r;
                        building = true;
                    } else {
                        wordBox = wordBox.united(r);
                    }
                    wordText.append(qc);
                }
                flushWord();
                if (lineHasChars)
                    ++lineIndex;
            }
        }
        result.hasText = !result.words.isEmpty();
    }
    fz_always(m_ctx) {
        if (stext)
            fz_drop_stext_page(m_ctx, stext);
        if (fzpage)
            fz_drop_page(m_ctx, fzpage);
    }
    fz_catch(m_ctx) {
        return {};
    }

    return result;
}

QString MuPdfEngine::extractText(int page) {
    std::lock_guard<std::mutex> lock(sharedMuPdfMutex());
    if (!m_ctx || !m_doc || page < 1 || page > m_pageCount)
        return {};

    fz_page* fzpage = nullptr;
    fz_stext_page* stext = nullptr;
    QString result;

    // The synthetic cover page carries no text.
    if (m_bodyHasCover && page == 1)
        return {};

    fz_try(m_ctx) {
        fzpage = fz_load_page(m_ctx, m_doc, bodyPageIndex(page));

        stext = newStextPage(m_ctx, fzpage);

        QByteArray textBuf;
        for (fz_stext_block* block = stext->first_block; block; block = block->next) {
            if (block->type != FZ_STEXT_BLOCK_TEXT)
                continue;
            for (fz_stext_line* line = block->u.t.first_line; line; line = line->next) {
                for (fz_stext_char* ch = line->first_char; ch; ch = ch->next) {
                    char buf[8];
                    int n = fz_runetochar(buf, ch->c);
                    textBuf.append(buf, n);
                }
                textBuf.append('\n');
            }
        }
        result = QString::fromUtf8(textBuf);
    }
    fz_always(m_ctx) {
        if (stext)
            fz_drop_stext_page(m_ctx, stext);
        if (fzpage)
            fz_drop_page(m_ctx, fzpage);
    }
    fz_catch(m_ctx) {
        return {};
    }

    return result;
}

QVector<LinkItem> MuPdfEngine::pageLinks(int page) {
    std::lock_guard<std::mutex> lock(sharedMuPdfMutex());
    if (!m_ctx || !m_doc || page < 1 || page > m_pageCount)
        return {};

    // The synthetic cover page is an engine-side image with no links.
    if (m_bodyHasCover && page == 1)
        return {};

    QVector<LinkItem> result;
    fz_page* fzpage = nullptr;
    fz_link* links = nullptr;

    fz_try(m_ctx) {
        fzpage = fz_load_page(m_ctx, m_doc, bodyPageIndex(page));
        links = fz_load_links(m_ctx, fzpage);

        for (fz_link* l = links; l; l = l->next) {
            if (!l->uri)
                continue;
            LinkItem item;
            item.bbox = QRectF(QPointF(l->rect.x0, l->rect.y0),
                               QPointF(l->rect.x1, l->rect.y1)).normalized();

            if (fz_is_external_link(m_ctx, l->uri)) {
                // External target: keep the raw URI for the OS handler.
                item.uri = QString::fromUtf8(l->uri);
            } else {
                const fz_link_dest dest = fz_resolve_link_dest(m_ctx, m_doc, l->uri);
                const int bodyPage = fz_page_number_from_location(m_ctx, m_doc, dest.loc);
                if (bodyPage >= 0) {
                    // bodyPage is 0-based within the body; shift to the public
                    // 1-based page numbering (with the synthetic cover if any).
                    item.destPage = bodyPage + 1 + (m_bodyHasCover ? 1 : 0);
                    // XYZ destinations carry the viewport-top coordinate; the
                    // other fit modes have no meaningful anchor (use page top).
                    if (dest.type == FZ_LINK_DEST_XYZ && dest.y > 0.0f) {
                        const PageInfo target = pageDimensionsRaw(bodyPage + 1);
                        if (target.height > 0) {
                            const float frac = dest.y / static_cast<float>(target.height);
                            item.anchorY = (std::clamp)(frac, 0.0f, 1.0f);
                        }
                    }
                }
            }
            result.append(item);
        }
    }
    fz_always(m_ctx) {
        if (links)
            fz_drop_link(m_ctx, links);
        if (fzpage)
            fz_drop_page(m_ctx, fzpage);
    }
    fz_catch(m_ctx) {
        return {};
    }

    return result;
}

QString MuPdfEngine::metadata(const QString& key) const {
    std::lock_guard<std::mutex> lock(sharedMuPdfMutex());
    if (!m_ctx || !m_doc)
        return {};

    QByteArray keyUtf8 = key.toUtf8();
    char value[256] = {};

    fz_try(m_ctx) {
        int len = fz_lookup_metadata(m_ctx, m_doc, keyUtf8.constData(), value, sizeof(value));
        if (len > 0)
            return QString::fromUtf8(value);
    }
    fz_catch(m_ctx) {
    }

    return {};
}

QVector<OutlineItem> MuPdfEngine::outline() const {
    std::lock_guard<std::mutex> lock(sharedMuPdfMutex());
    if (!m_ctx || !m_doc)
        return {};

    QVector<OutlineItem> items;
    fz_outline* root = nullptr;

    fz_try(m_ctx) {
        root = fz_load_outline(m_ctx, m_doc);
    }
    fz_catch(m_ctx) {
        return {};
    }

    if (!root)
        return {};

    std::function<void(fz_outline*, QVector<OutlineItem>&)> walk =
        [&](fz_outline* node, QVector<OutlineItem>& out) {
            while (node) {
                OutlineItem item;
                item.title = QString::fromUtf8(node->title);
                // MuPDF resolves the destination into fz_outline::page for
                // most formats, but not for EPUB (see resolveOutlineTarget).
                item.resolved = resolveOutlineTarget(node, item.pageNo,
                                                      item.anchorY);
                if (node->down)
                    walk(node->down, item.children);
                out.append(item);
                node = node->next;
            }
        };

    walk(root, items);
    fz_drop_outline(m_ctx, root);

    return items;
}

// Resolves an outline entry's destination.
//
// MuPDF resolves the destination into fz_outline::page for most formats:
// PDF via the generic loader (source/fitz/outline.c), XPS via
// source/xps/xps-outline.c, HTML/MOBI via htdoc_update_outline
// (source/html/html-doc.c). The EPUB loader is the exception: it leaves
// page at fz_make_location(-1, -1) and carries the raw target only in
// fz_outline::uri (source/html/epub-doc.c, both the NCX and the nav
// parser). Without resolving that URI the EPUB table of contents renders
// but every entry points at page 0, which the controller clamps to page 1.
//
// The URI is resolved through the same public API pageLinks() already uses
// for in-page links (fz_resolve_link_dest), so a TOC entry and the
// equivalent link inside the page always land on the same spot.
bool MuPdfEngine::resolveOutlineTarget(const fz_outline* node, int& pageNo,
                                        float& anchorY) const {
    pageNo = 0;
    anchorY = 0.0f;
    if (!node)
        return false;

    // Fast path: MuPDF already resolved the destination into the node.
    if (node->page.chapter >= 0 && node->page.page >= 0) {
        // MuPDF pages are 1-based; shift by the synthetic cover if any so
        // outline targets materialize on the same public page.
        pageNo = node->page.page + 1 + (m_bodyHasCover ? 1 : 0);
        return true;
    }

    if (!node->uri)
        return false;

    // Slow path: the format's outline loader left the destination in the URI
    // only (EPUB). Resolve it the same way pageLinks() resolves in-page links.
    //
    // The result is written straight into the caller's storage: MuPDF's error
    // handling is setjmp/longjmp based, so no local of this frame may be
    // relied on across the fz_try block.
    fz_try(m_ctx) {
        const fz_link_dest dest = fz_resolve_link_dest(m_ctx, m_doc, node->uri);
        if (dest.loc.chapter >= 0) {
            const int bodyPage = fz_page_number_from_location(m_ctx, m_doc, dest.loc);
            if (bodyPage >= 0) {
                // bodyPage is 0-based within the body; shift to the public
                // 1-based page numbering (with the synthetic cover if any).
                pageNo = bodyPage + 1 + (m_bodyHasCover ? 1 : 0);
                // XYZ destinations carry the viewport-top coordinate; the
                // other fit modes have no meaningful anchor (use page top).
                // Reflowable formats paginate into A5 slices, so a fragment
                // target lands mid-page.
                if (dest.type == FZ_LINK_DEST_XYZ && dest.y > 0.0f) {
                    const PageInfo target = pageDimensionsRaw(bodyPage + 1);
                    if (target.height > 0) {
                        const float frac = dest.y / static_cast<float>(target.height);
                        anchorY = (std::clamp)(frac, 0.0f, 1.0f);
                    }
                }
            }
        }
    }
    fz_catch(m_ctx) {
        pageNo = 0;
        anchorY = 0.0f;
    }

    return pageNo > 0;
}

// Assumes the caller holds the shared MuPDF lock.
PageInfo MuPdfEngine::pageDimensionsRaw(int bodyPage) const {
    if (!m_ctx || !m_doc || bodyPage < 1)
        return {};

    fz_page* fzpage = nullptr;
    PageInfo info;

    fz_try(m_ctx) {
        fzpage = fz_load_page(m_ctx, m_doc, bodyPage - 1);
        fz_rect bounds = fz_bound_page(m_ctx, fzpage);
        info.width = static_cast<int>(bounds.x1 - bounds.x0);
        info.height = static_cast<int>(bounds.y1 - bounds.y0);
    }
    fz_always(m_ctx) {
        if (fzpage)
            fz_drop_page(m_ctx, fzpage);
    }
    fz_catch(m_ctx) {
        return {};
    }

    return info;
}

PageInfo MuPdfEngine::pageDimensions(int page) const {
    std::lock_guard<std::mutex> lock(sharedMuPdfMutex());
    if (!m_ctx || !m_doc || page < 1 || page > m_pageCount)
        return {};

    // Synthetic cover page shares the body page size.
    if (m_bodyHasCover && page == 1)
        return pageDimensionsRaw(1);

    return pageDimensionsRaw(bodyPageIndex(page) + 1);
}

QVector<TextMatch> MuPdfEngine::searchText(int page, const QString& needle, bool matchCase) {
    std::lock_guard<std::mutex> lock(sharedMuPdfMutex());
    if (!m_ctx || !m_doc || page < 1 || page > m_pageCount || needle.isEmpty())
        return {};

    // The synthetic cover page has no searchable text.
    if (m_bodyHasCover && page == 1)
        return {};

    fz_page* fzpage = nullptr;
    fz_stext_page* stext = nullptr;
    float pageWidth = 0.0f;
    float pageHeight = 0.0f;

    // Normalized match rects for this page (filled inside fz_try).
    QVector<QRectF> rects;

    // Search always walks the structured-text glyphs ourselves so case
    // sensitivity is exactly what the toolbar requests (Qt::CaseSensitive /
    // Qt::CaseInsensitive). MuPDF's built-in fz_search only does
    // case-insensitive and has extra normalization quirks, so it is not used;
    // this keeps "match case off" / "match case on" deterministic.
    const Qt::CaseSensitivity cs = matchCase ? Qt::CaseSensitive : Qt::CaseInsensitive;
    const QString needleNorm = matchCase ? needle : needle.toLower();

    fz_try(m_ctx) {
        fzpage = fz_load_page(m_ctx, m_doc, bodyPageIndex(page));

        const fz_rect bounds = fz_bound_page(m_ctx, fzpage);
        pageWidth = bounds.x1 - bounds.x0;
        pageHeight = bounds.y1 - bounds.y0;
        if (pageWidth < 1.0f || pageHeight < 1.0f) {
            // Page too small to hold coordinates; no hits are possible.
        } else {
            stext = newStextPage(m_ctx, fzpage);

            QVector<SearchGlyph> glyphs;
            int lineNo = 0;
            for (fz_stext_block* block = stext->first_block; block; block = block->next) {
                if (block->type != FZ_STEXT_BLOCK_TEXT)
                    continue;
                for (fz_stext_line* line = block->u.t.first_line; line; line = line->next) {
                    for (fz_stext_char* ch = line->first_char; ch; ch = ch->next) {
                        glyphs.append(SearchGlyph{QChar(ch->c),
                                                  quadRect(ch->quad).normalized(), lineNo});
                    }
                    ++lineNo;
                }
            }

            if (!glyphs.isEmpty()) {
                // Flatten glyphs to a string. Whitespace glyphs are kept so a
                // multi-word phrase on one visual line matches ("Competitive
                // Forces"), and a space is inserted at line boundaries so a
                // phrase that wraps still matches ("Competitive\nForces").
                // Consecutive whitespace collapses to one separator; separators
                // carry no geometry (index -1).
                QString run;
                QVector<int> runGlyph; // glyph index or -1 for a separator
                run.reserve(glyphs.size());
                runGlyph.reserve(glyphs.size());
                int lastLine = glyphs.first().line;
                for (int i = 0; i < glyphs.size(); ++i) {
                    const SearchGlyph& g = glyphs[i];
                    if (i > 0 && g.line != lastLine && !run.isEmpty() &&
                        !run.endsWith(QLatin1Char(' '))) {
                        run.append(QLatin1Char(' '));
                        runGlyph.append(-1);
                    }
                    if (g.c.isSpace()) {
                        if (!run.isEmpty() && !run.endsWith(QLatin1Char(' '))) {
                            run.append(QLatin1Char(' '));
                            runGlyph.append(-1);
                        }
                    } else {
                        run.append(g.c);
                        runGlyph.append(i);
                    }
                    lastLine = g.line;
                }
                const QString runNorm = matchCase ? run : run.toLower();

                // Substring search over the run honoring the case mode; union
                // each match's glyph rects into one normalized page-space rect.
                int from = 0;
                while (from <= run.size()) {
                    const int pos = runNorm.indexOf(needleNorm, from, cs);
                    if (pos < 0)
                        break;
                    QRectF box;
                    const int last = pos + needle.size();
                    for (int i = pos; i < last; ++i) {
                        const int gi = runGlyph[i];
                        if (gi >= 0 && gi < glyphs.size()) {
                            const QRectF r = glyphs[gi].box;
                            box = box.isNull() ? r : box.united(r);
                        }
                    }
                    if (!box.isNull()) {
                        rects.append(QRectF(box.x() / pageWidth,
                                            box.y() / pageHeight,
                                            box.width() / pageWidth,
                                            box.height() / pageHeight));
                    }
                    from = pos + 1;
                }
            }
        }
    }
    fz_always(m_ctx) {
        if (stext)
            fz_drop_stext_page(m_ctx, stext);
        if (fzpage)
            fz_drop_page(m_ctx, fzpage);
    }
    fz_catch(m_ctx) {
        return {};
    }

    if (rects.isEmpty())
        return {};
    TextMatch match;
    match.page = page;
    match.rects = std::move(rects);
    return {match};
}
