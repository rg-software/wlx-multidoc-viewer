#ifndef EPUBREPAIR_H
#define EPUBREPAIR_H

#include <QByteArray>

// Rebuilds an EPUB ZIP archive in memory with table-of-contents references
// stripped from its OPF package document: removes spine toc="..." attributes
// and removes the "nav" token from manifest item properties="..." attributes.
// Every other entry and the entry order are preserved; OPF bytes are left
// untouched when there is nothing to strip (and other entries are byte-copied).
// Returns false (clearing output) when input is not a readable ZIP, lacks
// META-INF/container.xml with a resolvable rootfile OPF entry, or the rebuilt
// archive cannot be written.
bool stripEpubTocFromArchive(const QByteArray& input, QByteArray* output);

#endif // EPUBREPAIR_H
