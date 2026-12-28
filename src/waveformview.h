#pragma once

#include "audioloader.h"
#include "mp3audio.h"

#include <QAbstractScrollArea>
#include <QBasicTimer>
#include <QList>
#include <QPixmap>

// Scrollable, zoomable waveform with a time ruler. Selections are whole frames.
class WaveformView : public QAbstractScrollArea
{
    Q_OBJECT
public:
    explicit WaveformView(QWidget *parent = nullptr);

    void setAudio(const Mp3Audio &audio, const QList<Peak> &peaks);
    void clear();
    void setRemoved(const QList<FrameRange> &removed);

    // Empty when begin == end.
    FrameRange selection() const { return m_selection; }
    void setSelection(FrameRange range);

    int playhead() const { return m_playhead; }
    bool isDraggingPlayhead() const { return m_dragging && m_playheadDrag; }
    // With `follow`, scrolls to keep the playhead in view.
    void setPlayhead(int frame, bool follow = false);

    void zoomIn() { zoom(1.5, viewport()->width() / 2); }
    void zoomOut() { zoom(1 / 1.5, viewport()->width() / 2); }
    void zoomToFit();

    // Horizontal position of a frame boundary in the viewport.
    int xForFrame(int frame) const;

    QSize sizeHint() const override { return {640, 240}; }

Q_SIGNALS:
    void selectionChanged();
    void playheadDragged(int frame); // still being moved
    void playheadMoved(int frame);   // the user clicked, or let go of the playhead

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void timerEvent(QTimerEvent *event) override;

private:
    void zoom(double factor, int anchorX);
    void updateScrollBar();
    double fitScale() const;
    int frameAt(int x) const; // nearest frame boundary
    int snappedFrameAt(int x) const; // the same, but the playhead if it is close
    int edgeAt(int x) const;  // 0: none, 1: selection start, 2: selection end
    int rulerHeight() const;
    void dragTo(int x);
    void redraw(); // for any change except the playhead
    void paintLayer(QPainter &painter) const;
    void paintRuler(QPainter &painter, const QRect &rect) const;

    int m_frameCount = 0;
    double m_secondsPerFrame = 0;
    int m_peaksPerFrame = 1;
    QList<Peak> m_peaks;
    QList<FrameRange> m_removed;
    FrameRange m_selection;
    int m_playhead = 0;

    double m_scale = 1; // pixels per frame
    bool m_fit = true;  // keep the whole file in view when resized
    bool m_dragging = false;
    bool m_playheadDrag = false; // dragging the playhead rather than a selection
    int m_pressX = 0;
    int m_dragX = 0;
    bool m_moved = false;
    int m_anchor = 0;   // the fixed end of the selection during a drag
    QBasicTimer m_autoScroll;
    QPixmap m_layer; // cached drawing; null when out of date
};
