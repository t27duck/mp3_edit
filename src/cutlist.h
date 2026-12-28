#pragma once

#include "mp3audio.h"

#include <QList>

// The pending cuts for one file, as frame ranges, with undo and redo.
class CutList
{
public:
    void reset(int frameCount);

    // Both return false, changing nothing, if the edit would have no effect
    // or would leave no audio.
    bool remove(FrameRange range);
    bool keepOnly(FrameRange range);
    bool canRemove(FrameRange range) const;
    bool canKeepOnly(FrameRange range) const;

    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    void undo();
    void redo();

    // Sorted, non-overlapping and non-adjacent.
    const QList<FrameRange> &removed() const { return m_removed; }
    bool isEmpty() const { return m_removed.isEmpty(); }
    int frameCount() const { return m_frameCount; }
    int keptFrames() const { return m_frameCount - count(m_removed); }

private:
    using Ranges = QList<FrameRange>;
    static int count(const Ranges &ranges);
    Ranges with(const Ranges &added) const;
    bool isUseful(const Ranges &ranges) const;
    bool apply(const Ranges &ranges);
    Ranges outside(FrameRange range) const;

    int m_frameCount = 0;
    Ranges m_removed;
    QList<Ranges> m_undo;
    QList<Ranges> m_redo;
};
