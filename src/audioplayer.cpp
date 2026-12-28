#include "audioplayer.h"
#include "pcmsource.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QMediaDevices>

AudioPlayer::AudioPlayer(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(30);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &AudioPlayer::update);
}

AudioPlayer::~AudioPlayer()
{
    release();
}

void AudioPlayer::setAudio(const Mp3Audio &audio)
{
    stop();
    m_audio = audio;
    m_removed.clear();
}

void AudioPlayer::setRemoved(const QList<FrameRange> &removed)
{
    m_removed = removed;
    if (m_source)
        m_source->setRemoved(removed);
}

void AudioPlayer::release()
{
    m_timer.stop();
    if (m_sink) {
        m_sink->disconnect(this);
        m_sink->reset(); // drop buffered audio rather than playing it out
    }
    m_sink.reset();
    m_source.reset();
}

void AudioPlayer::play(FrameRange range)
{
    release();
    const QAudioDevice device = QMediaDevices::defaultAudioOutput();
    if (device.isNull()) {
        setState(Stopped);
        Q_EMIT failed(tr("No audio output device was found."));
        return;
    }
    QAudioFormat format;
    format.setSampleRate(m_audio.sampleRate());
    format.setChannelCount(m_audio.channels());
    format.setSampleFormat(QAudioFormat::Int16);

    m_range = range;
    m_source = std::make_unique<PcmSource>(m_audio, m_removed, range);
    m_sink = std::make_unique<QAudioSink>(device, format);
    m_sink->setBufferSize(format.bytesForDuration(200000)); // rides out brief UI stalls
    m_sink->setVolume(m_volume);
    m_sink->start(m_source.get());
    if (m_sink->error() != QAudio::NoError) {
        release();
        setState(Stopped);
        Q_EMIT failed(tr("The audio output could not be opened."));
        return;
    }
    m_timer.start();
    setState(Playing);
}

void AudioPlayer::pause()
{
    if (m_state != Playing)
        return;
    m_timer.stop();
    m_sink->suspend();
    setState(Paused);
}

void AudioPlayer::resume()
{
    if (m_state != Paused)
        return;
    m_sink->resume();
    m_timer.start();
    setState(Playing);
}

void AudioPlayer::stop()
{
    release();
    setState(Stopped);
}

void AudioPlayer::setState(State state)
{
    if (m_state == state)
        return;
    m_state = state;
    Q_EMIT stateChanged();
}

// Polled while playing, which also avoids tearing the sink down from its own signals.
void AudioPlayer::update()
{
    const QAudio::Error error = m_sink->error();
    if (error == QAudio::OpenError || error == QAudio::IOError || error == QAudio::FatalError) {
        stop();
        Q_EMIT failed(tr("Audio playback was interrupted."));
        return;
    }
    if (m_sink->state() == QAudio::IdleState && m_source->isFinished()) {
        stop();
        Q_EMIT finished();
        return;
    }
    const qint64 samples = m_sink->processedUSecs() * m_audio.sampleRate() / 1000000;
    Q_EMIT positionChanged(m_source->frameAtOutput(samples));
}
