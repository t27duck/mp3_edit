#include "audiopanel.h"
#include "audioloader.h"
#include "audioplayer.h"
#include "pcmsource.h"
#include "tagutil.h"
#include "waveformview.h"

#include <QAction>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

using namespace tagutil;

AudioPanel::AudioPanel(QWidget *parent)
    : QWidget(parent)
    , m_player(new AudioPlayer(this))
{
    // --- Shown while loading, or when the audio can't be edited ---
    auto *messagePage = new QWidget;
    m_message = new QLabel;
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_progress = new QProgressBar;
    m_progress->setMaximumWidth(320);
    auto *messageLayout = new QVBoxLayout(messagePage);
    messageLayout->addStretch(1);
    messageLayout->addWidget(m_message);
    messageLayout->addWidget(m_progress, 0, Qt::AlignHCenter);
    messageLayout->addStretch(1);

    // --- Editor ---
    m_wave = new WaveformView;
    connect(m_wave, &WaveformView::selectionChanged, this, &AudioPanel::updateControls);
    connect(m_wave, &WaveformView::playheadMoved, this, &AudioPanel::seek);
    connect(m_wave, &WaveformView::playheadDragged, this, &AudioPanel::showPositionText);
    connect(m_player, &AudioPlayer::stateChanged, this, &AudioPanel::updateControls);
    connect(m_player, &AudioPlayer::positionChanged, this, &AudioPanel::showPosition);
    connect(m_player, &AudioPlayer::finished, this, [this] { showPosition(m_playStart); });
    connect(m_player, &AudioPlayer::failed, this, [this](const QString &message) {
        QMessageBox::warning(this, tr("Playback"), message);
    });

    // Shortcuts work only within this tab, so text fields elsewhere keep their own undo.
    const auto addAction = [this](const QString &text, const QKeySequence &key, auto slot) {
        auto *action = new QAction(text, this);
        action->setShortcut(key);
        action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        if (!key.isEmpty())
            action->setToolTip(QStringLiteral("%1 (%2)").arg(text, key.toString(QKeySequence::NativeText)));
        connect(action, &QAction::triggered, this, slot);
        this->addAction(action);
        return action;
    };
    const auto first = [](QKeySequence::StandardKey key) { return QKeySequence::keyBindings(key).value(0); };
    m_play = addAction(tr("Play"), QKeySequence(Qt::Key_Space), &AudioPanel::togglePlay);
    m_stop = addAction(tr("Stop"), {}, [this] { m_player->stop(); showPosition(m_playStart); });
    m_playSelection = addAction(tr("Play Selection"), QKeySequence(Qt::SHIFT | Qt::Key_Space), &AudioPanel::playSelection);
    m_remove = addAction(tr("Remove Selection"), QKeySequence(Qt::Key_Delete), &AudioPanel::removeSelection);
    m_keep = addAction(tr("Keep Only Selection"), {}, &AudioPanel::keepSelection);
    m_undo = addAction(tr("Undo"), first(QKeySequence::Undo), [this] { m_cuts.undo(); onCutsEdited(); });
    m_redo = addAction(tr("Redo"), first(QKeySequence::Redo), [this] { m_cuts.redo(); onCutsEdited(); });
    auto *zoomOut = addAction(tr("Zoom Out"), first(QKeySequence::ZoomOut), [this] { m_wave->zoomOut(); });
    auto *zoomIn = addAction(tr("Zoom In"), first(QKeySequence::ZoomIn), [this] { m_wave->zoomIn(); });
    auto *zoomFit = addAction(tr("Show All"), {}, [this] { m_wave->zoomToFit(); });

    const auto addButtons = [](QHBoxLayout *layout, const QList<QAction *> &actions) {
        for (QAction *action : actions) {
            auto *button = new QToolButton;
            button->setDefaultAction(action);
            button->setToolButtonStyle(Qt::ToolButtonTextOnly);
            layout->addWidget(button);
        }
    };
    auto *editRow = new QHBoxLayout;
    addButtons(editRow, {m_play, m_stop, m_playSelection});
    editRow->addSpacing(12);
    addButtons(editRow, {m_remove, m_keep, m_undo, m_redo});
    editRow->addStretch(1);
    addButtons(editRow, {zoomOut, zoomIn, zoomFit});

    const auto addTime = [this](const QString &name) {
        auto *edit = new QLineEdit;
        edit->setMaximumWidth(120);
        edit->setPlaceholderText(QStringLiteral("0:00.000"));
        edit->setAccessibleName(name);
        return edit;
    };
    m_start = addTime(tr("Selection start"));
    m_end = addTime(tr("Selection end"));
    connect(m_start, &QLineEdit::editingFinished, this, [this] { commitTimes(true); });
    connect(m_end, &QLineEdit::editingFinished, this, [this] { commitTimes(false); });
    m_length = new QLabel;
    m_position = new QLabel;
    m_durations = new QLabel;
    auto *timeRow = new QHBoxLayout;
    timeRow->addWidget(new QLabel(tr("Selection:")));
    timeRow->addWidget(m_start);
    timeRow->addWidget(new QLabel(tr("to")));
    timeRow->addWidget(m_end);
    timeRow->addWidget(m_length);
    timeRow->addStretch(1);
    timeRow->addWidget(m_position);
    timeRow->addSpacing(12);
    timeRow->addWidget(m_durations);

    m_editor = new QWidget;
    auto *editorLayout = new QVBoxLayout(m_editor);
    editorLayout->addLayout(editRow);
    editorLayout->addWidget(m_wave, 1);
    editorLayout->addLayout(timeRow);

    m_stack = new QStackedWidget;
    m_stack->addWidget(messagePage);
    m_stack->addWidget(m_editor);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_stack);
    showMessage(QString(), false);
}

AudioPanel::~AudioPanel()
{
    pauseLoading();
}

// --- Loading ----------------------------------------------------------------

void AudioPanel::setFile(const QString &path)
{
    pauseLoading();
    m_path = path;
    m_attempted = false;
    m_ready = false;
    m_audio.clear();
    m_player->setAudio(m_audio);
    m_playStart = 0;
    m_cuts.reset(0);
    m_wave->clear();
    updateControls();
    showMessage(QString(), false);
    if (isVisible())
        startLoading();
}

void AudioPanel::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (!m_attempted)
        startLoading();
}

void AudioPanel::pauseLoading()
{
    if (!m_loader)
        return;
    m_loader->disconnect(this);
    m_loader->requestInterruption();
    m_loader->wait();
    delete m_loader;
    m_loader = nullptr;
    m_attempted = false;
}

void AudioPanel::resumeLoading()
{
    if (!m_attempted && isVisible())
        startLoading();
}

void AudioPanel::startLoading()
{
    if (m_path.isEmpty())
        return;
    m_attempted = true;
    m_progress->setValue(0);
    showMessage(tr("Reading audio…"), true);
    m_loader = new AudioLoader(m_path, this);
    connect(m_loader, &AudioLoader::progress, m_progress, &QProgressBar::setValue);
    connect(m_loader, &QThread::finished, this, &AudioPanel::onLoaded);
    m_loader->start(QThread::LowPriority);
}

void AudioPanel::onLoaded()
{
    AudioLoader *loader = m_loader;
    m_loader = nullptr;
    loader->deleteLater();
    if (loader->succeeded()) {
        m_audio = loader->audio();
        m_cuts.reset(m_audio.frameCount());
        m_wave->setAudio(m_audio, loader->peaks());
        m_player->setAudio(m_audio);
        m_ready = true;
        showPosition(0);
        m_stack->setCurrentWidget(m_editor);
        updateControls();
    } else {
        showMessage(tr("The audio in this file can’t be edited:\n%1\n\nYou can still edit its tags.")
                        .arg(loader->error()), false);
    }
    Q_EMIT loadingFinished();
}

void AudioPanel::showMessage(const QString &text, bool busy)
{
    m_message->setText(text);
    m_progress->setVisible(busy);
    m_stack->setCurrentIndex(0);
}

// --- Playback ---------------------------------------------------------------

bool AudioPanel::hasAudio(FrameRange range) const
{
    return PcmSource::nextKept(m_cuts.removed(), range.begin) < range.end;
}

void AudioPanel::startPlaying(FrameRange range)
{
    m_playStart = range.begin;
    m_player->play(range);
}

void AudioPanel::togglePlay()
{
    switch (m_player->state()) {
    case AudioPlayer::Playing:
        m_player->pause();
        break;
    case AudioPlayer::Paused:
        m_player->resume();
        break;
    case AudioPlayer::Stopped: {
        FrameRange range{m_wave->playhead(), m_audio.frameCount()};
        if (!hasAudio(range))
            range.begin = 0; // nothing left after the playhead
        startPlaying(range);
        break;
    }
    }
}

void AudioPanel::playSelection()
{
    if (hasAudio(m_wave->selection()))
        startPlaying(m_wave->selection());
}

// The user moved the playhead: carry on from there, or just stay there.
void AudioPanel::seek(int frame)
{
    const FrameRange range{frame, m_audio.frameCount()};
    m_playStart = frame;
    if (m_player->state() == AudioPlayer::Playing && hasAudio(range))
        startPlaying(range);
    else
        m_player->stop();
    showPosition(frame);
}

void AudioPanel::showPosition(int frame)
{
    if (m_wave->isDraggingPlayhead())
        return; // don't pull it out of the user's hand
    m_wave->setPlayhead(frame, true);
    showPositionText(frame);
}

void AudioPanel::showPositionText(int frame)
{
    m_position->setText(tr("Position: %1").arg(formatTimestamp(timeOf(frame))));
}

// --- Editing ----------------------------------------------------------------

void AudioPanel::removeSelection()
{
    if (m_cuts.remove(m_wave->selection()))
        onCutsEdited();
}

void AudioPanel::keepSelection()
{
    if (m_cuts.keepOnly(m_wave->selection()))
        onCutsEdited();
}

void AudioPanel::onCutsEdited()
{
    m_wave->setRemoved(m_cuts.removed());
    m_player->setRemoved(m_cuts.removed());
    m_wave->setSelection({});
    updateControls();
    Q_EMIT cutsChanged();
}

qint64 AudioPanel::timeOf(int frame) const
{
    return m_ready ? std::llround(double(frame) * m_audio.samplesPerFrame() * 1000 / m_audio.sampleRate()) : 0;
}

int AudioPanel::frameAt(qint64 ms) const
{
    const double frame = double(ms) * m_audio.sampleRate() / (1000.0 * m_audio.samplesPerFrame());
    return static_cast<int>(std::min<double>(std::round(frame), m_audio.frameCount()));
}

void AudioPanel::commitTimes(bool startEdited)
{
    QLineEdit *edit = startEdited ? m_start : m_end;
    if (!m_ready || !edit->isModified())
        return;
    const qint64 ms = parseTimestamp(edit->text());
    if (ms >= 0) {
        FrameRange range = m_wave->selection();
        if (range.begin == range.end)
            range = {0, m_audio.frameCount()};
        // Keep at least one frame selected if the edges would cross.
        const int frame = frameAt(ms);
        if (startEdited) {
            range.begin = std::min(frame, m_audio.frameCount() - 1);
            range.end = std::max(range.end, range.begin + 1);
        } else {
            range.end = std::max(frame, 1);
            range.begin = std::min(range.begin, range.end - 1);
        }
        m_wave->setSelection(range);
    }
    updateControls(); // show the snapped time, or restore the old one
}

void AudioPanel::updateControls()
{
    const FrameRange s = m_wave->selection();
    const bool selected = s.begin != s.end;
    m_start->setText(selected ? formatTimestamp(timeOf(s.begin)) : QString());
    m_end->setText(selected ? formatTimestamp(timeOf(s.end)) : QString());
    m_length->setText(selected ? tr("(%1)").arg(formatTimestamp(timeOf(s.end - s.begin)))
                               : tr("Drag on the waveform to select"));
    m_play->setText(m_player->state() == AudioPlayer::Playing ? tr("Pause") : tr("Play"));
    m_play->setEnabled(m_ready);
    m_stop->setEnabled(m_player->state() != AudioPlayer::Stopped);
    m_playSelection->setEnabled(selected && hasAudio(s));
    m_remove->setEnabled(m_cuts.canRemove(s));
    m_keep->setEnabled(m_cuts.canKeepOnly(s));
    m_undo->setEnabled(m_cuts.canUndo());
    m_redo->setEnabled(m_cuts.canRedo());

    QString text = tr("Original: %1").arg(formatTimestamp(timeOf(m_cuts.frameCount())));
    if (!m_cuts.isEmpty())
        text += QStringLiteral("   ·   ") + tr("After cuts: %1").arg(formatTimestamp(timeOf(m_cuts.keptFrames())));
    m_durations->setText(text);
}
