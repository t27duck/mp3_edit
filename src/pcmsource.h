#pragma once

#include "mp3audio.h"

#include "../third_party/minimp3/minimp3.h"

#include <QIODevice>
#include <QList>

// Decodes audio on demand as 16-bit PCM, skipping removed parts. The cuts may be
// changed while playing. A read never blocks; it returns no data once finished.
class PcmSource : public QIODevice
{
public:
    // Plays the kept frames within `range`.
    PcmSource(const Mp3Audio &audio, const QList<FrameRange> &removed, FrameRange range,
              QObject *parent = nullptr);

    void setRemoved(const QList<FrameRange> &removed) { m_removed = removed; }
    bool isFinished() const { return m_finished && m_pending.isEmpty(); }

    // The original frame heard after `samples` samples (per channel) of output.
    int frameAtOutput(qint64 samples) const;

    // First frame at or after `frame` that isn't removed; may be past the end.
    static int nextKept(const QList<FrameRange> &removed, int frame);

    bool isSequential() const override { return true; }
    bool atEnd() const override { return isFinished(); }
    qint64 bytesAvailable() const override;

protected:
    qint64 readData(char *data, qint64 maxSize) override;
    qint64 writeData(const char *, qint64) override { return -1; }

private:
    struct Run {
        qint64 output; // frames of output before this run
        int frame;     // original frame it starts at
    };

    bool decodeNext();
    void decode(int frame);

    Mp3Audio m_audio;
    QList<FrameRange> m_removed;
    int m_next;
    int m_end;
    int m_decoded = -2; // last frame given to the decoder
    qint64 m_outputFrames = 0;
    QList<Run> m_runs;
    QByteArray m_frame;   // the most recently decoded frame
    QByteArray m_pending; // decoded but not yet read
    bool m_finished = false;
    mp3dec_t m_decoder;
};
