#include "tagdocument.h"
#include "tagutil.h"

#include <QFile>
#include <QStringList>

#include <attachedpictureframe.h>
#include <commentsframe.h>
#include <id3v1tag.h>
#include <id3v2header.h>
#include <id3v2tag.h>
#include <mpegfile.h>
#include <mpegproperties.h>
#include <textidentificationframe.h>

using namespace tagutil;
using TagLib::ID3v2::AttachedPictureFrame;
using TagLib::ID3v2::CommentsFrame;
using TagLib::ID3v2::TextIdentificationFrame;

TagDocument::TagDocument(QObject *parent)
    : QObject(parent)
{
}

TagDocument::~TagDocument() = default;

bool TagDocument::open(const QString &path, QString *error)
{
    const QByteArray encoded = QFile::encodeName(path);
    auto file = std::make_unique<TagLib::MPEG::File>(encoded.constData(), true,
                                                     TagLib::AudioProperties::Accurate);
    // TagLib happily "opens" non-MP3 files, so also require a real MPEG audio frame.
    if (!file->isOpen() || !file->isValid() || !file->audioProperties()
        || file->firstFrameOffset() < 0 || file->audioProperties()->lengthInMilliseconds() <= 0) {
        if (error)
            *error = tr("The file could not be read as an MP3 file.");
        return false;
    }

    m_originalVersion = file->hasID3v2Tag()
        ? QStringLiteral("ID3v2.%1").arg(file->ID3v2Tag()->header()->majorVersion())
        : tr("no ID3v2 tag");

    m_file = std::move(file);
    m_tag = m_file->ID3v2Tag(true);
    m_path = path;
    setModified(false);
    return true;
}

bool TagDocument::save(QString *error)
{
    if (!isOpen())
        return false;
    if (isReadOnly()) {
        if (error)
            *error = tr("The file is read-only.");
        return false;
    }

    // Write ID3v2.4 only. StripNone leaves any ID3v1/APE tags exactly as they are.
    const bool ok = m_file->save(TagLib::MPEG::File::ID3v2, TagLib::File::StripNone,
                                 TagLib::ID3v2::v4, TagLib::File::DoNotDuplicate);
    if (!ok) {
        if (error)
            *error = tr("TagLib failed to write the file.");
        return false;
    }

    // Reopen so in-memory state (header version, offsets) matches the disk.
    const QString path = m_path;
    close();
    return open(path, error);
}

void TagDocument::close()
{
    m_tag = nullptr;
    m_file.reset();
    m_path.clear();
    m_originalVersion.clear();
    setModified(false);
}

bool TagDocument::isOpen() const
{
    return m_file != nullptr;
}

bool TagDocument::isReadOnly() const
{
    return m_file && m_file->readOnly();
}

void TagDocument::markModified()
{
    setModified(true);
}

void TagDocument::setModified(bool m)
{
    if (m_modified == m)
        return;
    m_modified = m;
    Q_EMIT modifiedChanged(m);
}

// ---------------------------------------------------------------------------
// Text frames

QString TagDocument::text(const char *frameId) const
{
    if (!m_tag)
        return {};
    const auto &frames = m_tag->frameListMap()[frameId];
    if (frames.isEmpty())
        return {};
    if (auto *tf = dynamic_cast<TextIdentificationFrame *>(frames.front())) {
        QStringList values;
        for (const auto &v : tf->fieldList())
            values << toQ(v);
        return values.join(QStringLiteral("; "));
    }
    return toQ(frames.front()->toString());
}

void TagDocument::setText(const char *frameId, const QString &value)
{
    if (!m_tag)
        return;
    const TagLib::ByteVector id(frameId);
    // Copy: removing frames mutates the map.
    const TagLib::ID3v2::FrameList frames = m_tag->frameListMap()[id];

    if (value.isEmpty()) {
        for (auto *f : frames)
            m_tag->removeFrame(f);
    } else if (!frames.isEmpty()) {
        auto it = frames.begin();
        if (auto *tf = dynamic_cast<TextIdentificationFrame *>(*it)) {
            tf->setTextEncoding(TagLib::String::UTF8);
            tf->setText(toT(value));
        }
        for (++it; it != frames.end(); ++it)
            m_tag->removeFrame(*it);
    } else {
        auto *tf = new TextIdentificationFrame(id, TagLib::String::UTF8);
        tf->setText(toT(value));
        m_tag->addFrame(tf);
    }
    setModified(true);
}

// ---------------------------------------------------------------------------
// Comment

static CommentsFrame *findPlainComment(TagLib::ID3v2::Tag *tag)
{
    for (auto *f : tag->frameListMap()["COMM"]) {
        auto *cf = dynamic_cast<CommentsFrame *>(f);
        if (cf && cf->description().isEmpty())
            return cf;
    }
    return nullptr;
}

QString TagDocument::comment() const
{
    if (!m_tag)
        return {};
    auto *cf = findPlainComment(m_tag);
    return cf ? toQ(cf->text()) : QString();
}

void TagDocument::setComment(const QString &value)
{
    if (!m_tag)
        return;
    auto *cf = findPlainComment(m_tag);
    if (value.isEmpty()) {
        if (cf)
            m_tag->removeFrame(cf);
    } else {
        if (!cf) {
            cf = new CommentsFrame(TagLib::String::UTF8);
            cf->setLanguage("eng");
            m_tag->addFrame(cf);
        }
        cf->setTextEncoding(TagLib::String::UTF8);
        cf->setText(toT(value));
    }
    setModified(true);
}

// ---------------------------------------------------------------------------
// Pictures

static QList<AttachedPictureFrame *> allPictures(TagLib::ID3v2::Tag *tag)
{
    QList<AttachedPictureFrame *> list;
    if (!tag)
        return list;
    for (auto *f : tag->frameListMap()["APIC"]) {
        if (auto *pf = dynamic_cast<AttachedPictureFrame *>(f))
            list << pf;
    }
    return list;
}

AttachedPictureFrame *TagDocument::frontCover() const
{
    for (auto *pf : allPictures(m_tag)) {
        if (pf->type() == AttachedPictureFrame::FrontCover)
            return pf;
    }
    return nullptr;
}

QList<AttachedPictureFrame *> TagDocument::otherPictures() const
{
    auto *front = frontCover();
    QList<AttachedPictureFrame *> list;
    for (auto *pf : allPictures(m_tag)) {
        if (pf != front)
            list << pf;
    }
    return list;
}

void TagDocument::setFrontCover(const QByteArray &data, const QString &mime)
{
    if (!m_tag)
        return;
    auto *pf = frontCover();
    if (!pf) {
        pf = new AttachedPictureFrame;
        pf->setType(AttachedPictureFrame::FrontCover);
        m_tag->addFrame(pf);
    }
    pf->setTextEncoding(TagLib::String::UTF8);
    pf->setMimeType(toT(mime));
    pf->setPicture(toTBytes(data));
    setModified(true);
}

void TagDocument::addPicture(const QByteArray &data, const QString &mime, int type)
{
    if (!m_tag)
        return;
    auto *pf = new AttachedPictureFrame;
    pf->setTextEncoding(TagLib::String::UTF8);
    pf->setType(static_cast<AttachedPictureFrame::Type>(type));
    pf->setMimeType(toT(mime));
    pf->setPicture(toTBytes(data));
    m_tag->addFrame(pf);
    setModified(true);
}

void TagDocument::setPictureType(AttachedPictureFrame *frame, int type)
{
    frame->setType(static_cast<AttachedPictureFrame::Type>(type));
    setModified(true);
}

QByteArray TagDocument::renderTag(qint64 lengthMs)
{
    if (!m_tag || m_tag->isEmpty())
        return {};
    TextIdentificationFrame *length = nullptr;
    if (const auto &frames = m_tag->frameListMap()["TLEN"]; !frames.isEmpty())
        length = dynamic_cast<TextIdentificationFrame *>(frames.front());
    TagLib::StringList original;
    if (length) {
        original = length->fieldList();
        length->setText(toT(QString::number(lengthMs)));
    }
    const QByteArray data = toQBytes(m_tag->render(TagLib::ID3v2::v4));
    if (length)
        length->setText(original);
    return data;
}

QStringList TagDocument::timedFrames() const
{
    QStringList found;
    if (!m_tag)
        return found;
    for (const char *id : {"CHAP", "CTOC", "SYLT", "ETCO", "SYTC", "MLLT", "ASPI", "POSS"}) {
        if (!m_tag->frameListMap()[id].isEmpty())
            found << QString::fromLatin1(id);
    }
    return found;
}

void TagDocument::removeFrame(TagLib::ID3v2::Frame *frame)
{
    if (!m_tag || !frame)
        return;
    m_tag->removeFrame(frame);
    setModified(true);
}

// ---------------------------------------------------------------------------
// Audio info

QString TagDocument::detectBitrateMode() const
{
    // TagLib reports "Info" (LAME CBR) and "Xing" (VBR) headers as the same type,
    // so peek at the first frame ourselves.
    auto *file = m_file.get();
    const TagLib::offset_t offset = file->firstFrameOffset();
    if (offset < 0)
        return {};
    file->seek(offset);
    const TagLib::ByteVector block = file->readBlock(256);
    if (block.find("Xing") >= 0)
        return QStringLiteral("VBR");
    if (block.find("VBRI") >= 0)
        return QStringLiteral("VBR");
    if (block.find("Info") >= 0)
        return QStringLiteral("CBR");
    return QStringLiteral("CBR (no VBR header)");
}

AudioInfo TagDocument::audioInfo() const
{
    AudioInfo info;
    if (!m_file)
        return info;

    QStringList parts;
    if (const auto *p = m_file->audioProperties()) {
        parts << formatDuration(p->lengthInMilliseconds());
        parts << tr("%1 kbps").arg(p->bitrate());
        parts << tr("%1 kHz").arg(p->sampleRate() / 1000.0, 0, 'f', p->sampleRate() % 1000 ? 1 : 0);
        switch (p->channelMode()) {
        case TagLib::MPEG::Header::Stereo: parts << tr("Stereo"); break;
        case TagLib::MPEG::Header::JointStereo: parts << tr("Joint Stereo"); break;
        case TagLib::MPEG::Header::DualChannel: parts << tr("Dual Channel"); break;
        case TagLib::MPEG::Header::SingleChannel: parts << tr("Mono"); break;
        }
        const QString mode = detectBitrateMode();
        if (!mode.isEmpty())
            parts << mode;
        QString version;
        switch (p->version()) {
        case TagLib::MPEG::Header::Version1: version = QStringLiteral("MPEG-1"); break;
        case TagLib::MPEG::Header::Version2: version = QStringLiteral("MPEG-2"); break;
        case TagLib::MPEG::Header::Version2_5: version = QStringLiteral("MPEG-2.5"); break;
        default: version = QStringLiteral("MPEG"); break;
        }
        parts << QStringLiteral("%1 Layer %2").arg(version).arg(p->layer());
    }
    info.summary = parts.join(QStringLiteral(" · "));
    info.tagVersion = m_originalVersion;

    if (m_file->hasID3v1Tag()) {
        auto *v1 = m_file->ID3v1Tag();
        QStringList bits;
        auto add = [&](const QString &label, const QString &value) {
            if (!value.isEmpty())
                bits << QStringLiteral("%1: %2").arg(label, value);
        };
        add(tr("Title"), toQ(v1->title()));
        add(tr("Artist"), toQ(v1->artist()));
        add(tr("Album"), toQ(v1->album()));
        add(tr("Year"), v1->year() ? QString::number(v1->year()) : QString());
        add(tr("Track"), v1->track() ? QString::number(v1->track()) : QString());
        add(tr("Genre"), toQ(v1->genre()));
        add(tr("Comment"), toQ(v1->comment()));
        info.id3v1 = bits.isEmpty() ? tr("present (empty)") : bits.join(QStringLiteral(" · "));
        info.id3v1Details = bits.join(QLatin1Char('\n'));
    }
    return info;
}
