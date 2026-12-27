#ifndef FB2REPAIR_H
#define FB2REPAIR_H

#include <QByteArray>

// Repairs duplicated '=' in XML start tags of a FictionBook document, e.g.
//   <a l:href=="http://...">  ->  <a l:href="http://...">
// such as produced by broken FB2 exporters and rejected by MuPDF's strict
// XML parser (FZ_ERROR_SYNTAX "missing quote character" at layout time).
// Only byte sequences outside quoted attribute values and outside comments /
// CDATA / processing instructions / end tags are touched, so non-ASCII
// encodings (e.g. windows-1251) are preserved verbatim.
// Returns true when at least one fix was applied; output is cleared otherwise.
bool repairFb2Xml(const QByteArray& input, QByteArray* output);

#endif // FB2REPAIR_H
