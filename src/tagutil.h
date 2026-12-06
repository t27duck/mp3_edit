#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <tbytevector.h>
#include <tstring.h>

namespace tagutil {

QString toQ(const TagLib::String &s);
TagLib::String toT(const QString &s);
QByteArray toQBytes(const TagLib::ByteVector &v);
TagLib::ByteVector toTBytes(const QByteArray &a);

// Turns numeric ID3 genres ("17", "(17)", "(17)Rock") into readable names.
QString resolveGenre(const QString &raw);
QStringList genreNames();

// APIC picture types (0..20).
int pictureTypeCount();
QString pictureTypeName(int type);

// Returns "image/jpeg", "image/png", or an empty string.
QString sniffImageMime(const QByteArray &data);
QString mimeShortName(const QString &mime);
QString mimeExtension(const QString &mime);

QString formatBytes(qint64 bytes);
QString formatDuration(int ms);

// e.g. "600×600 · JPEG · 45.2 KB"
QString describeImage(const QByteArray &data, const QString &mime);

} // namespace tagutil
