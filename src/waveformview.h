#pragma once

#include "audioloader.h"
#include "mp3audio.h"

#include <QAbstractScrollArea>
#include <QBasicTimer>
#include <QList>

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

    void zoomIn() { zoom(1.5, viewport()->width() / 2); }
    void zoomOut() { zoom(1 / 1.5, viewport()->width() / 2); }
    void zoomToFit();

    // Horizontal position of a frame boundary in the viewport.
    int xForFrame(int frame) const;

    QSize sizeHint() const override { return {640, 240}; }

Q_SIGNALS:
    void selectionChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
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
    int edgeAt(int x) const;  // 0: none, 1: selection start, 2: selection end
    void dragTo(int x);
    void paintRuler(QPainter &painter, const QRect &rect) const;

    int m_frameCount = 0;
    double m_secondsPerFrame = 0;
    int m_peaksPerFrame = 1;
    QList<Peak> m_peaks;
    QList<FrameRange> m_removed;
    FrameRange m_selection;

    double m_scale = 1; // pixels per frame
    bool m_fit = true;  // keep the whole file in view when resized
    bool m_dragging = false;
    int m_pressX = 0;
    int m_dragX = 0;
    bool m_moved = false;
    int m_anchor = 0;   // the fixed end of the selection during a drag
    QBasicTimer m_autoScroll;
};
