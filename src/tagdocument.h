#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include <memory>

namespace TagLib {
namespace MPEG { class File; }
namespace ID3v2 { class Tag; class Frame; class AttachedPictureFrame; }
}

struct AudioInfo {
    QString summary;   // "3:45 · 320 kbps · 44.1 kHz · Joint Stereo · CBR · MPEG-1 Layer 3"
    QString tagVersion; // "ID3v2.3", "no ID3v2 tag"
    QString id3v1;      // one-line summary, or empty if absent
    QString id3v1Details;
};

// Wraps an open MP3 file. All edits go straight into the in-memory ID3v2 tag;
// nothing touches the disk until save().
class TagDocument : public QObject
{
    Q_OBJECT
public:
    explicit TagDocument(QObject *parent = nullptr);
    ~TagDocument() override;

    bool open(const QString &path, QString *error);
    bool save(QString *error);
    void close();

    bool isOpen() const;
    bool isReadOnly() const;
    bool isModified() const { return m_modified; }
    QString path() const { return m_path; }

    TagLib::ID3v2::Tag *tag() const { return m_tag; }
    AudioInfo audioInfo() const;

    // Simple text frames (T***). Multiple values are joined with "; ".
    QString text(const char *frameId) const;
    void setText(const char *frameId, const QString &value);

    // COMM frame with an empty description.
    QString comment() const;
    void setComment(const QString &value);

    // Pictures
    TagLib::ID3v2::AttachedPictureFrame *frontCover() const;
    QList<TagLib::ID3v2::AttachedPictureFrame *> otherPictures() const;
    void setFrontCover(const QByteArray &data, const QString &mime);
    void addPicture(const QByteArray &data, const QString &mime, int type);
    void setPictureType(TagLib::ID3v2::AttachedPictureFrame *frame, int type);

    // The current tag as ID3v2.4 bytes, or nothing if it is empty. If the tag states
    // the audio length (TLEN), the given length is written instead.
    QByteArray renderTag(qint64 lengthMs);
    // IDs of frames that refer to positions in the audio, such as chapters.
    QStringList timedFrames() const;

    void removeFrame(TagLib::ID3v2::Frame *frame);

    // Call after mutating a frame directly.
    void markModified();

Q_SIGNALS:
    void modifiedChanged(bool modified);

private:
    void setModified(bool m);
    QString detectBitrateMode() const;

    std::unique_ptr<TagLib::MPEG::File> m_file;
    TagLib::ID3v2::Tag *m_tag = nullptr;
    QString m_path;
    QString m_originalVersion;
    bool m_modified = false;
};
