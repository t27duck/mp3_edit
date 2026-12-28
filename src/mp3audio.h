#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

// Half-open range of audio frame indices: [begin, end).
struct FrameRange {
    int begin = 0;
    int end = 0;
};

// The MPEG Layer III audio of an MP3 file held in memory, indexed by frame.
// cut() losslessly drops whole frames; audio is never decoded or re-encoded.
class Mp3Audio
{
public:
    struct Frame {
        qsizetype offset = 0; // position in the file
        int size = 0;         // bytes, including the header
        qint64 mainData = 0;  // start of the compressed data in m_mainData
        int mainSize = 0;
        bool intact = true;   // false if the data it depends on is missing
    };

    struct CutResult {
        QByteArray file;      // complete new file, including the original tags
        // For each audio frame written, the original frame index, or -1 for a
        // silent frame inserted because the data after a join did not fit.
        QList<int> sourceFrames;
        qsizetype id3v2Size = 0; // size of the ID3v2 tag at the start of `file`
        int enlargedFrames = 0; // frames moved to a higher bitrate slot to fit
    };

    // On failure returns false, sets *error, and leaves the object empty.
    bool load(const QByteArray &file, QString *error);
    void clear();

    // The Xing/Info/VBRI header frame, if any, is not counted.
    const QList<Frame> &frames() const { return m_frames; }
    int frameCount() const { return static_cast<int>(m_frames.size()); }
    int samplesPerFrame() const { return m_samplesPerFrame; }
    int sampleRate() const { return m_sampleRate; }
    int channels() const { return m_channels; }
    qint64 durationMs() const;
    const QByteArray &file() const { return m_file; }

    // Ranges may overlap and be in any order. Fails if no frame would remain.
    bool cut(const QList<FrameRange> &removed, CutResult *result, QString *error) const;

private:
    QByteArray buildInfoFrame(const QList<int> &frameSizes, const QByteArray &audio,
                              bool constantBitrate, bool keepsStart, bool keepsEnd) const;

    QByteArray m_file;
    QByteArray m_mainData; // main data areas of all frames, joined
    QList<Frame> m_frames;
    qsizetype m_id3v2Size = 0;
    qsizetype m_audioStart = 0; // everything before is copied verbatim (ID3v2)
    qsizetype m_tailStart = 0;  // everything after is copied verbatim (APE, ID3v1)
    int m_samplesPerFrame = 0;
    int m_sampleRate = 0;
    int m_channels = 0;
    QByteArray m_lameTag; // 36-byte LAME extension of the original header, or empty
    quint32 m_vbrQuality = 0;
    bool m_hasVbrQuality = false;
};
