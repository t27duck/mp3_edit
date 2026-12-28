#pragma once

#include "cutlist.h"
#include "mp3audio.h"

#include <QWidget>

class AudioLoader;
class QAction;
class QLabel;
class QLineEdit;
class QProgressBar;
class QStackedWidget;
class WaveformView;

// The Audio tab: waveform, selection, and cuts with undo.
class AudioPanel : public QWidget
{
    Q_OBJECT
public:
    explicit AudioPanel(QWidget *parent = nullptr);
    ~AudioPanel() override;

    // Discards any cuts. The file is read when the panel is first shown.
    // An empty path clears the panel.
    void setFile(const QString &path);

    // Call around anything that rewrites the file, so it is never read halfway.
    void pauseLoading();
    void resumeLoading();

    bool isReady() const { return m_ready; }
    const Mp3Audio &audio() const { return m_audio; }
    const CutList &cuts() const { return m_cuts; }

Q_SIGNALS:
    void cutsChanged();
    void loadingFinished();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void startLoading();
    void onLoaded();
    void showMessage(const QString &text, bool busy);

    void removeSelection();
    void keepSelection();
    void onCutsEdited();
    void updateControls();
    void commitTimes(bool startEdited);

    qint64 timeOf(int frame) const; // milliseconds
    int frameAt(qint64 ms) const;

    QString m_path;
    AudioLoader *m_loader = nullptr;
    bool m_attempted = false; // loading has started, finished or failed
    bool m_ready = false;
    Mp3Audio m_audio;
    CutList m_cuts;

    QStackedWidget *m_stack;
    QWidget *m_editor;
    QLabel *m_message;
    QProgressBar *m_progress;
    WaveformView *m_wave;
    QLineEdit *m_start;
    QLineEdit *m_end;
    QLabel *m_length;
    QLabel *m_durations;
    QAction *m_remove;
    QAction *m_keep;
    QAction *m_undo;
    QAction *m_redo;
};
