#pragma once

#include "mp3audio.h"

#include <QList>
#include <QString>
#include <QThread>

// Lowest and highest sample in a short stretch of audio, over all channels.
struct Peak {
    qint16 low = 0;
    qint16 high = 0;
};

// Samples per Peak. Divides both possible frame lengths (1152 and 576).
constexpr int kSamplesPerPeak = 144;

// Reads and decodes a file in the background to build its waveform.
// Read the results only after finished(). Stop with requestInterruption().
class AudioLoader : public QThread
{
    Q_OBJECT
public:
    explicit AudioLoader(const QString &path, QObject *parent = nullptr);

    bool succeeded() const { return m_ok; }
    const QString &error() const { return m_error; }
    const Mp3Audio &audio() const { return m_audio; }
    const QList<Peak> &peaks() const { return m_peaks; }

Q_SIGNALS:
    void progress(int percent);

protected:
    void run() override;

private:
    QString m_path;
    QString m_error;
    Mp3Audio m_audio;
    QList<Peak> m_peaks;
    bool m_ok = false;
};
