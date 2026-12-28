#include "audioloader.h"

#include "../third_party/minimp3/minimp3.h"

#include <QFile>

#include <algorithm>

AudioLoader::AudioLoader(const QString &path, QObject *parent)
    : QThread(parent)
    , m_path(path)
{
}

void AudioLoader::run()
{
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly)) {
        m_error = file.errorString();
        return;
    }
    const QByteArray data = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        m_error = file.errorString();
        return;
    }
    if (isInterruptionRequested() || !m_audio.load(data, &m_error))
        return;

    const int peaksPerFrame = m_audio.samplesPerFrame() / kSamplesPerPeak;
    const int count = m_audio.frameCount();
    m_peaks.resize(qsizetype(count) * peaksPerFrame);
    Peak *peak = m_peaks.data();

    mp3dec_t decoder;
    mp3dec_init(&decoder);
    mp3d_sample_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    int reported = -1;
    for (int i = 0; i < count; ++i) {
        if (isInterruptionRequested())
            return;
        const Mp3Audio::Frame &f = m_audio.frames()[i];
        mp3dec_frame_info_t info;
        const auto *bytes = reinterpret_cast<const uint8_t *>(data.constData()) + f.offset;
        const int samples = mp3dec_decode_frame(&decoder, bytes, f.size, pcm, &info);
        // An undecodable frame gives no samples and is drawn as silence.
        const int perPeak = kSamplesPerPeak * m_audio.channels();
        for (int p = 0; p < peaksPerFrame; ++p, ++peak) {
            if (samples != m_audio.samplesPerFrame())
                continue;
            const auto range = std::minmax_element(pcm + p * perPeak, pcm + (p + 1) * perPeak);
            *peak = {*range.first, *range.second};
        }
        const int percent = static_cast<int>(qint64(i + 1) * 100 / count);
        if (percent != reported)
            Q_EMIT progress(reported = percent);
    }
    m_ok = true;
}
