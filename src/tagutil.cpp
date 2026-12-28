#include "tagutil.h"

#include <QCollator>
#include <QImageReader>
#include <QBuffer>
#include <QRegularExpression>

#include <id3v1genres.h>

#include <algorithm>

namespace tagutil {

QString toQ(const TagLib::String &s)
{
    return QString::fromStdString(s.to8Bit(true));
}

TagLib::String toT(const QString &s)
{
    return TagLib::String(s.toStdString(), TagLib::String::UTF8);
}

QByteArray toQBytes(const TagLib::ByteVector &v)
{
    return QByteArray(v.data(), static_cast<qsizetype>(v.size()));
}

TagLib::ByteVector toTBytes(const QByteArray &a)
{
    return TagLib::ByteVector(a.constData(), static_cast<unsigned int>(a.size()));
}

QString resolveGenre(const QString &raw)
{
    const QString s = raw.trimmed();

    static const QRegularExpression bare(QStringLiteral(R"(^\(?(\d{1,3})\)?$)"));
    if (const auto m = bare.match(s); m.hasMatch()) {
        const QString name = toQ(TagLib::ID3v1::genre(m.captured(1).toInt()));
        return name.isEmpty() ? s : name;
    }

    // ID3v2.3 style "(17)Rock" or "(17)" refinements: prefer the text part.
    static const QRegularExpression prefixed(QStringLiteral(R"(^\((\d{1,3})\)(.+)$)"));
    if (const auto m = prefixed.match(s); m.hasMatch())
        return m.captured(2).trimmed();

    if (s == QLatin1String("RX") || s == QLatin1String("(RX)"))
        return QStringLiteral("Remix");
    if (s == QLatin1String("CR") || s == QLatin1String("(CR)"))
        return QStringLiteral("Cover");

    return s;
}

QStringList genreNames()
{
    QStringList list;
    for (const auto &g : TagLib::ID3v1::genreList())
        list << toQ(g);
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(list.begin(), list.end(), [&](const QString &a, const QString &b) {
        return collator.compare(a, b) < 0;
    });
    list.removeDuplicates();
    return list;
}

int pictureTypeCount()
{
    return 21;
}

QString pictureTypeName(int type)
{
    static const char *names[] = {
        "Other",
        "File Icon (32×32 PNG)",
        "Other File Icon",
        "Front Cover",
        "Back Cover",
        "Leaflet Page",
        "Media (e.g. CD label)",
        "Lead Artist",
        "Artist",
        "Conductor",
        "Band",
        "Composer",
        "Lyricist",
        "Recording Location",
        "During Recording",
        "During Performance",
        "Movie/Video Screen Capture",
        "Coloured Fish",
        "Illustration",
        "Band Logo",
        "Publisher Logo",
    };
    if (type < 0 || type >= pictureTypeCount())
        return QStringLiteral("Unknown (%1)").arg(type);
    return QString::fromUtf8(names[type]);
}

QString sniffImageMime(const QByteArray &data)
{
    if (data.startsWith("\xFF\xD8\xFF"))
        return QStringLiteral("image/jpeg");
    if (data.startsWith("\x89PNG\r\n\x1A\n"))
        return QStringLiteral("image/png");
    return {};
}

QString mimeShortName(const QString &mime)
{
    const QString m = mime.toLower();
    if (m == QLatin1String("image/jpeg") || m == QLatin1String("image/jpg"))
        return QStringLiteral("JPEG");
    if (m == QLatin1String("image/png"))
        return QStringLiteral("PNG");
    if (m.isEmpty())
        return QStringLiteral("unknown format");
    return m.startsWith(QLatin1String("image/")) ? m.mid(6).toUpper() : m;
}

QString mimeExtension(const QString &mime)
{
    const QString m = mime.toLower();
    if (m == QLatin1String("image/png"))
        return QStringLiteral("png");
    if (m == QLatin1String("image/gif"))
        return QStringLiteral("gif");
    if (m == QLatin1String("image/webp"))
        return QStringLiteral("webp");
    return QStringLiteral("jpg");
}

QString formatBytes(qint64 bytes)
{
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 2);
}

QString formatDuration(int ms)
{
    const int total = (ms + 500) / 1000;
    const int h = total / 3600;
    const int m = (total / 60) % 60;
    const int s = total % 60;
    if (h > 0)
        return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

QString formatTimestamp(qint64 ms)
{
    const QChar zero = QLatin1Char('0');
    const qint64 h = ms / 3600000;
    const qint64 m = (ms / 60000) % 60;
    const QString rest = QStringLiteral(":%1.%2").arg((ms / 1000) % 60, 2, 10, zero).arg(ms % 1000, 3, 10, zero);
    if (h > 0)
        return QStringLiteral("%1:%2").arg(h).arg(m, 2, 10, zero) + rest;
    return QString::number(m) + rest;
}

qint64 parseTimestamp(const QString &text)
{
    static const QRegularExpression re(QStringLiteral(R"(^(?:(?:(\d{1,4}):)?(\d{1,4}):)?(\d{1,6}(?:\.\d*)?)$)"));
    const auto match = re.match(text.trimmed());
    if (!match.hasMatch())
        return -1;
    const bool hasHours = match.hasCaptured(1);
    const bool hasMinutes = match.hasCaptured(2);
    const int minutes = match.captured(2).toInt();
    const double seconds = match.captured(3).toDouble();
    if ((hasMinutes && seconds >= 60) || (hasHours && minutes >= 60))
        return -1;
    return match.captured(1).toLongLong() * 3600000 + minutes * qint64(60000) + qRound64(seconds * 1000);
}

QString describeImage(const QByteArray &data, const QString &mime)
{
    QByteArray copy = data;
    QBuffer buf(&copy);
    buf.open(QIODevice::ReadOnly);
    QImageReader reader(&buf);
    const QSize size = reader.size();

    QStringList parts;
    if (size.isValid())
        parts << QStringLiteral("%1×%2").arg(size.width()).arg(size.height());
    else
        parts << QStringLiteral("unreadable image");
    parts << mimeShortName(mime);
    parts << formatBytes(data.size());
    return parts.join(QStringLiteral(" · "));
}

} // namespace tagutil
