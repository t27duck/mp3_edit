#include "pcmsource.h"

#include <algorithm>
#include <cstring>

PcmSource::PcmSource(const Mp3Audio &audio, const QList<FrameRange> &removed, FrameRange range, QObject *parent)
    : QIODevice(parent)
    , m_audio(audio)
    , m_removed(removed)
    , m_next(std::max(0, range.begin))
    , m_end(std::min(range.end, audio.frameCount()))
{
    mp3dec_init(&m_decoder);
    open(QIODevice::ReadOnly | QIODevice::Unbuffered);
}

int PcmSource::nextKept(const QList<FrameRange> &removed, int frame)
{
    for (const FrameRange &r : removed) { // sorted
        if (frame >= r.begin && frame < r.end)
            frame = r.end;
    }
    return frame;
}

int PcmSource::frameAtOutput(qint64 samples) const
{
    if (m_runs.isEmpty())
        return m_next;
    const qint64 output = std::min(samples / m_audio.samplesPerFrame(), std::max<qint64>(0, m_outputFrames - 1));
    auto run = std::upper_bound(m_runs.cbegin(), m_runs.cend(), output,
                                [](qint64 value, const Run &r) { return value < r.output; });
    if (run != m_runs.cbegin())
        --run;
    return run->frame + static_cast<int>(output - run->output);
}

qint64 PcmSource::bytesAvailable() const
{
    const qint64 frameBytes = qint64(m_audio.samplesPerFrame()) * m_audio.channels() * 2;
    return QIODevice::bytesAvailable() + m_pending.size() + (m_finished ? 0 : frameBytes);
}

void PcmSource::decode(int frame)
{
    const Mp3Audio::Frame &f = m_audio.frames()[frame];
    mp3d_sample_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    mp3dec_frame_info_t info;
    const auto *bytes = reinterpret_cast<const uint8_t *>(m_audio.file().constData()) + f.offset;
    const int samples = mp3dec_decode_frame(&m_decoder, bytes, f.size, pcm, &info);
    const qsizetype size = qsizetype(m_audio.samplesPerFrame()) * m_audio.channels() * 2;
    if (samples == m_audio.samplesPerFrame())
        m_frame = QByteArray(reinterpret_cast<const char *>(pcm), size);
    else
        m_frame = QByteArray(size, '\0'); // undecodable: keep time with silence
    m_decoded = frame;
}

bool PcmSource::decodeNext()
{
    const int frame = nextKept(m_removed, m_next);
    if (frame >= m_end) {
        m_finished = true;
        return false;
    }
    if (frame != m_decoded + 1) {
        // After a jump, the decoder needs the two previous frames for its overlap and
        // filter state, and those need the data they refer back to (at most 511 bytes).
        int from = std::max(0, frame - 2);
        for (int bytes = 0; from > 0 && bytes < 511;)
            bytes += std::max(1, m_audio.frames()[--from].size - 38);
        mp3dec_init(&m_decoder);
        while (from < frame)
            decode(from++);
    }
    decode(frame);
    if (m_runs.isEmpty() || m_runs.last().frame + (m_outputFrames - m_runs.last().output) != frame)
        m_runs.append({m_outputFrames, frame});
    ++m_outputFrames;
    m_next = frame + 1;
    m_pending = m_frame;
    return true;
}

qint64 PcmSource::readData(char *data, qint64 maxSize)
{
    qint64 done = 0;
    while (done < maxSize) {
        if (m_pending.isEmpty() && (m_finished || !decodeNext()))
            break;
        const qint64 n = std::min<qint64>(maxSize - done, m_pending.size());
        std::memcpy(data + done, m_pending.constData(), static_cast<size_t>(n));
        m_pending.remove(0, n);
        done += n;
    }
    return done;
}
