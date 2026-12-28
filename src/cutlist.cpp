#include "cutlist.h"

#include <algorithm>

void CutList::reset(int frameCount)
{
    *this = CutList();
    m_frameCount = frameCount;
}

int CutList::count(const Ranges &ranges)
{
    int n = 0;
    for (const FrameRange &r : ranges)
        n += r.end - r.begin;
    return n;
}

// The current cuts plus `added`, normalized.
CutList::Ranges CutList::with(const Ranges &added) const
{
    Ranges all;
    for (FrameRange r : m_removed + added) {
        r.begin = std::max(0, r.begin);
        r.end = std::min(m_frameCount, r.end);
        if (r.begin < r.end)
            all.append(r);
    }
    std::sort(all.begin(), all.end(), [](const FrameRange &a, const FrameRange &b) { return a.begin < b.begin; });
    Ranges merged;
    for (const FrameRange &r : std::as_const(all)) {
        if (!merged.isEmpty() && r.begin <= merged.last().end)
            merged.last().end = std::max(merged.last().end, r.end);
        else
            merged.append(r);
    }
    return merged;
}

CutList::Ranges CutList::outside(FrameRange range) const
{
    return {{0, range.begin}, {range.end, m_frameCount}};
}

bool CutList::isUseful(const Ranges &ranges) const
{
    // Cuts only ever grow, so an unchanged count means an unchanged list.
    const int n = count(ranges);
    return n > count(m_removed) && n < m_frameCount;
}

bool CutList::apply(const Ranges &ranges)
{
    if (!isUseful(ranges))
        return false;
    m_undo.append(m_removed);
    m_redo.clear();
    m_removed = ranges;
    return true;
}

bool CutList::canRemove(FrameRange range) const
{
    return range.begin < range.end && isUseful(with({range}));
}

bool CutList::canKeepOnly(FrameRange range) const
{
    return range.begin < range.end && isUseful(with(outside(range)));
}

bool CutList::remove(FrameRange range)
{
    return range.begin < range.end && apply(with({range}));
}

bool CutList::keepOnly(FrameRange range)
{
    return range.begin < range.end && apply(with(outside(range)));
}

void CutList::undo()
{
    if (!canUndo())
        return;
    m_redo.append(m_removed);
    m_removed = m_undo.takeLast();
}

void CutList::redo()
{
    if (!canRedo())
        return;
    m_undo.append(m_removed);
    m_removed = m_redo.takeLast();
}
