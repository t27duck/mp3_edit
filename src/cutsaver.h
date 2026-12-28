#pragma once

#include "mp3audio.h"

#include <QList>
#include <QString>

class TagDocument;

// Writes the document's current tag, including unsaved edits, together with the
// audio minus `removed`, to `path`. An existing file is replaced atomically and only
// once the complete output has been checked, so a failure leaves it as it was.
// The document itself is not changed.
bool saveCutFile(TagDocument &doc, const Mp3Audio &audio, const QList<FrameRange> &removed,
                 const QString &path, QString *error);

// "/dir/Song.mp3" -> "/dir/Song (edited).mp3", numbered if that already exists.
QString suggestCutPath(const QString &path);
