#include "waveformview.h"
#include "tagutil.h"

#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace {
constexpr double kMaxScale = 16; // pixels per frame
constexpr int kEdgeGrab = 5;     // pixels either side of a selection edge
constexpr int kSnap = 7;         // pixels either side of the playhead
}

WaveformView::WaveformView(QWidget *parent)
    : QAbstractScrollArea(parent)
{
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumHeight(140);
    setAccessibleName(tr("Waveform"));
    viewport()->setMouseTracking(true);
}

void WaveformView::setAudio(const Mp3Audio &audio, const QList<Peak> &peaks)
{
    clear();
    m_frameCount = audio.frameCount();
    m_secondsPerFrame = double(audio.samplesPerFrame()) / audio.sampleRate();
    m_peaksPerFrame = audio.samplesPerFrame() / kSamplesPerPeak;
    m_peaks = peaks;
    zoomToFit();
}

void WaveformView::clear()
{
    m_frameCount = 0;
    m_peaks.clear();
    m_removed.clear();
    m_selection = {};
    m_playhead = 0;
    m_dragging = false;
    m_autoScroll.stop();
    updateScrollBar();
    redraw();
}

void WaveformView::setRemoved(const QList<FrameRange> &removed)
{
    m_removed = removed;
    redraw();
}

void WaveformView::setSelection(FrameRange range)
{
    range.begin = std::clamp(range.begin, 0, m_frameCount);
    range.end = std::clamp(range.end, range.begin, m_frameCount);
    if (range.begin == range.end)
        range = {};
    if (range.begin == m_selection.begin && range.end == m_selection.end)
        return;
    m_selection = range;
    redraw();
    Q_EMIT selectionChanged();
}

void WaveformView::setPlayhead(int frame, bool follow)
{
    frame = std::clamp(frame, 0, m_frameCount);
    if (frame != m_playhead) {
        m_playhead = frame;
        // Always the whole view: with fractional display scaling, repainting strips
        // leaves gaps where their edges fall between screen pixels.
        viewport()->update();
    }
    if (follow && !m_dragging) {
        const int x = xForFrame(frame);
        if (x < 0 || x >= viewport()->width())
            horizontalScrollBar()->setValue(horizontalScrollBar()->value() + x - viewport()->width() / 10);
    }
}

// --- Geometry ---------------------------------------------------------------

double WaveformView::fitScale() const
{
    return m_frameCount ? double(std::max(1, viewport()->width())) / m_frameCount : 1;
}

void WaveformView::zoomToFit()
{
    m_fit = true;
    m_scale = fitScale();
    updateScrollBar();
    redraw();
}

void WaveformView::zoom(double factor, int anchorX)
{
    if (!m_frameCount)
        return;
    const double anchor = (horizontalScrollBar()->value() + anchorX) / m_scale;
    const double fit = fitScale();
    m_scale = std::clamp(m_scale * factor, fit, std::max(fit, kMaxScale));
    m_fit = m_scale <= fit;
    updateScrollBar();
    horizontalScrollBar()->setValue(static_cast<int>(std::lround(anchor * m_scale)) - anchorX);
    redraw();
}

void WaveformView::updateScrollBar()
{
    const int width = viewport()->width();
    const int total = m_fit ? width : static_cast<int>(std::ceil(m_frameCount * m_scale));
    horizontalScrollBar()->setPageStep(width);
    horizontalScrollBar()->setSingleStep(std::max(1, width / 20));
    horizontalScrollBar()->setRange(0, std::max(0, total - width));
}

int WaveformView::xForFrame(int frame) const
{
    return static_cast<int>(std::lround(frame * m_scale)) - horizontalScrollBar()->value();
}

int WaveformView::frameAt(int x) const
{
    const double frame = (x + horizontalScrollBar()->value()) / m_scale;
    return static_cast<int>(std::clamp<double>(std::round(frame), 0, m_frameCount));
}

int WaveformView::snappedFrameAt(int x) const
{
    return std::abs(x - xForFrame(m_playhead)) <= kSnap ? m_playhead : frameAt(x);
}

int WaveformView::edgeAt(int x) const
{
    if (m_selection.begin == m_selection.end)
        return 0;
    const int start = std::abs(x - xForFrame(m_selection.begin));
    const int end = std::abs(x - xForFrame(m_selection.end));
    if (std::min(start, end) > kEdgeGrab)
        return 0;
    // Pressing on the playhead starts a selection there, even with an edge close by.
    if (std::abs(x - xForFrame(m_playhead)) < std::min(start, end))
        return 0;
    // When the edges are close together, pick by side so both stay reachable.
    if (start == end)
        return x < xForFrame(m_selection.begin) ? 1 : 2;
    return start < end ? 1 : 2;
}

int WaveformView::rulerHeight() const
{
    return viewport()->fontMetrics().height() + 8;
}

// --- Events -----------------------------------------------------------------

void WaveformView::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    if (m_fit || m_scale < fitScale())
        zoomToFit();
    else
        updateScrollBar();
}

void WaveformView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_frameCount)
        return;
    const QPoint pos = event->position().toPoint();
    const int x = pos.x();
    m_playheadDrag = pos.y() < rulerHeight(); // the ruler, including the playhead's arrow
    if (m_playheadDrag) {
        m_dragging = true;
        m_pressX = x;
        m_moved = true; // respond at once
        dragTo(x);
        return;
    }
    const int edge = edgeAt(x);
    const bool extend = event->modifiers() & Qt::ShiftModifier && m_selection.begin != m_selection.end;
    if (edge)
        m_anchor = edge == 1 ? m_selection.end : m_selection.begin;
    else if (extend)
        m_anchor = frameAt(x) < (m_selection.begin + m_selection.end) / 2 ? m_selection.end : m_selection.begin;
    else
        m_anchor = snappedFrameAt(x);
    m_dragging = true;
    m_moved = edge != 0; // clicking an edge must not clear the selection
    m_pressX = x;
    if (extend && !edge) {
        m_moved = true;
        dragTo(x);
    }
}

void WaveformView::mouseMoveEvent(QMouseEvent *event)
{
    const int x = event->position().toPoint().x();
    if (!m_dragging) {
        const bool ruler = m_frameCount && event->position().y() < rulerHeight();
        viewport()->setCursor(ruler ? Qt::SizeHorCursor : edgeAt(x) ? Qt::SplitHCursor : Qt::ArrowCursor);
        return;
    }
    if (std::abs(x - m_pressX) >= QApplication::startDragDistance())
        m_moved = true;
    else if (x == m_pressX || !m_moved)
        return;
    dragTo(x);
    // Keep scrolling while the pointer is held outside the view.
    if (x < 0 || x >= viewport()->width()) {
        if (!m_autoScroll.isActive())
            m_autoScroll.start(30, this);
    } else {
        m_autoScroll.stop();
    }
}

void WaveformView::dragTo(int x)
{
    m_dragX = x;
    x = std::clamp(x, 0, viewport()->width());
    if (m_playheadDrag) {
        const int frame = frameAt(x);
        setPlayhead(frame);
        Q_EMIT playheadDragged(frame);
        return;
    }
    const int frame = snappedFrameAt(x);
    setSelection({std::min(m_anchor, frame), std::max(m_anchor, frame)});
}

void WaveformView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_dragging)
        return;
    m_dragging = false;
    m_autoScroll.stop();
    if (!m_moved) {
        setSelection({});
        // Not snapped, so the playhead can be nudged by clicking close to it.
        const int frame = frameAt(m_pressX);
        setPlayhead(frame);
        Q_EMIT playheadMoved(frame);
    } else if (m_playheadDrag) {
        Q_EMIT playheadMoved(m_playhead);
    }
}

void WaveformView::timerEvent(QTimerEvent *event)
{
    if (event->timerId() != m_autoScroll.timerId()) {
        QAbstractScrollArea::timerEvent(event);
        return;
    }
    const int overshoot = m_dragX < 0 ? m_dragX : m_dragX - viewport()->width() + 1;
    horizontalScrollBar()->setValue(horizontalScrollBar()->value() + std::clamp(overshoot, -40, 40));
    dragTo(m_dragX);
}

void WaveformView::wheelEvent(QWheelEvent *event)
{
    if (event->modifiers() & Qt::ControlModifier) {
        zoom(std::pow(1.25, event->angleDelta().y() / 120.0), event->position().toPoint().x());
    } else {
        QPoint delta = event->pixelDelta();
        if (delta.isNull())
            delta = event->angleDelta() * viewport()->width() / 1200;
        const int step = std::abs(delta.x()) > std::abs(delta.y()) ? delta.x() : delta.y();
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - step);
    }
    event->accept();
}

// --- Painting ---------------------------------------------------------------

void WaveformView::paintRuler(QPainter &painter, const QRect &rect) const
{
    static const double steps[] = {0.05, 0.1, 0.25, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600};
    const double pixelsPerSecond = m_scale / m_secondsPerFrame;
    const QFontMetrics fm = painter.fontMetrics();
    const int labelWidth = fm.horizontalAdvance(QStringLiteral("0:00:00.000")) + 16;
    double step = steps[std::size(steps) - 1];
    for (double s : steps) {
        if (s * pixelsPerSecond >= labelWidth) {
            step = s;
            break;
        }
    }
    painter.setPen(palette().color(QPalette::WindowText));
    painter.drawLine(rect.bottomLeft(), rect.bottomRight());
    const int offset = horizontalScrollBar()->value();
    const double duration = m_frameCount * m_secondsPerFrame;
    for (auto i = static_cast<qint64>(offset / pixelsPerSecond / step); i * step <= duration; ++i) {
        const int x = static_cast<int>(std::lround(i * step * pixelsPerSecond)) - offset;
        if (x > rect.right())
            break;
        const qint64 ms = std::llround(i * step * 1000);
        const QString label = step < 1 ? tagutil::formatTimestamp(ms)
                                       : tagutil::formatDuration(static_cast<int>(ms));
        painter.drawLine(x, rect.bottom() - 5, x, rect.bottom());
        painter.drawText(x + 4, rect.top() + fm.ascent() + 1, label);
    }
}

void WaveformView::redraw()
{
    m_layer = QPixmap();
    viewport()->update();
}

void WaveformView::changeEvent(QEvent *event)
{
    QAbstractScrollArea::changeEvent(event);
    redraw(); // colors or font may differ
}

void WaveformView::scrollContentsBy(int, int)
{
    redraw();
}

void WaveformView::paintEvent(QPaintEvent *)
{
    if (!m_frameCount)
        return;
    const qreal ratio = viewport()->devicePixelRatio();
    const QSize pixels = (QSizeF(viewport()->size()) * ratio).toSize();
    if (m_layer.size() != pixels || m_layer.devicePixelRatio() != ratio) {
        m_layer = QPixmap(pixels);
        m_layer.setDevicePixelRatio(ratio);
        m_layer.fill(viewport()->palette().color(viewport()->backgroundRole()));
        QPainter layerPainter(&m_layer);
        layerPainter.setFont(viewport()->font());
        paintLayer(layerPainter);
    }

    QPainter painter(viewport());
    painter.drawPixmap(0, 0, m_layer);

    // Red reads against both the waveform and the background in light and dark themes.
    const int top = rulerHeight();
    const int x = std::min(xForFrame(m_playhead), viewport()->width() - 1);
    const QColor red(0xE0, 0x30, 0x30);
    painter.fillRect(QRect(x, top - 6, 1, viewport()->height() - top + 6), red);
    painter.setPen(red);
    painter.setBrush(red);
    painter.drawPolygon(QPolygon({{x - 5, top - 7}, {x + 5, top - 7}, {x, top - 1}}));
}

// Everything but the playhead, which moves too often to redraw all this each time.
void WaveformView::paintLayer(QPainter &painter) const
{
    const QRect area = viewport()->rect();
    const int rulerHeight = this->rulerHeight();
    const QRect wave = area.adjusted(0, rulerHeight, 0, 0);
    painter.fillRect(QRect(0, 0, area.width(), rulerHeight), palette().window());

    const auto spanRect = [&](const FrameRange &r) {
        const int left = std::max(xForFrame(r.begin), -1);
        const int right = std::min(xForFrame(r.end), area.width() + 1);
        return QRect(left, wave.top(), right - left, wave.height());
    };

    QColor muted = palette().color(QPalette::Text);
    muted.setAlphaF(0.3f);
    QColor hatch = palette().color(QPalette::Text);
    hatch.setAlphaF(0.12f);
    for (const FrameRange &r : m_removed)
        painter.fillRect(spanRect(r), QBrush(hatch, Qt::BDiagPattern));

    const bool selected = m_selection.begin != m_selection.end;
    if (selected) {
        QColor fill = palette().color(QPalette::Highlight);
        fill.setAlphaF(0.3f);
        painter.fillRect(spanRect(m_selection), fill);
    }

    const double middle = wave.center().y();
    const double half = wave.height() / 2.0 - 4;
    const int offset = horizontalScrollBar()->value();
    const double peaksPerPixel = m_peaksPerFrame / m_scale;
    const QColor normal = palette().color(QPalette::Text);
    auto cut = m_removed.cbegin();
    for (int x = 0; x < area.width(); ++x) {
        const auto first = static_cast<qsizetype>((x + offset) * peaksPerPixel);
        if (first >= m_peaks.size())
            break;
        const auto last = std::clamp(static_cast<qsizetype>((x + offset + 1) * peaksPerPixel), first + 1, m_peaks.size());
        int low = 0, high = 0;
        for (qsizetype i = first; i < last; ++i) {
            low = std::min<int>(low, m_peaks[i].low);
            high = std::max<int>(high, m_peaks[i].high);
        }
        while (cut != m_removed.cend() && xForFrame(cut->end) <= x)
            ++cut;
        const bool removed = cut != m_removed.cend() && xForFrame(cut->begin) <= x;
        // Rectangles rather than lines, so columns meet exactly at any display scale.
        const double top = middle - high * half / 32768;
        const double height = std::max(1.0, (high - low) * half / 32768);
        painter.fillRect(QRectF(x, top, 1, height), removed ? muted : normal);
    }

    if (selected) {
        painter.setPen(QPen(palette().color(QPalette::Highlight), 2));
        for (int frame : {m_selection.begin, m_selection.end}) {
            const int x = std::clamp(xForFrame(frame), -2, area.width() + 2);
            painter.drawLine(x, wave.top(), x, wave.bottom());
        }
    }
    paintRuler(painter, QRect(0, 0, area.width(), rulerHeight));
}
