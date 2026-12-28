#pragma once

#include "mp3audio.h"

#include <QList>
#include <QObject>
#include <QTimer>

#include <memory>

class PcmSource;
class QAudioSink;

// Plays an Mp3Audio with its pending cuts skipped. Positions are original frames.
class AudioPlayer : public QObject
{
    Q_OBJECT
public:
    enum State { Stopped, Playing, Paused };

    explicit AudioPlayer(QObject *parent = nullptr);
    ~AudioPlayer() override;

    void setAudio(const Mp3Audio &audio); // stops playback
    void setRemoved(const QList<FrameRange> &removed);
    void setVolume(qreal volume) { m_volume = volume; }

    void play(FrameRange range);
    void pause();
    void resume();
    void stop();

    State state() const { return m_state; }
    FrameRange range() const { return m_range; }

Q_SIGNALS:
    void stateChanged();
    void positionChanged(int frame);
    void finished(); // reached the end by itself; state is already Stopped
    void failed(const QString &message);

private:
    void setState(State state);
    void release();
    void update();

    Mp3Audio m_audio;
    QList<FrameRange> m_removed;
    FrameRange m_range;
    State m_state = Stopped;
    qreal m_volume = 1;
    std::unique_ptr<PcmSource> m_source;
    std::unique_ptr<QAudioSink> m_sink;
    QTimer m_timer;
};
