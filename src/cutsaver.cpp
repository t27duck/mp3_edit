#include "cutsaver.h"
#include "tagdocument.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>

bool saveCutFile(TagDocument &doc, const Mp3Audio &audio, const QList<FrameRange> &removed,
                 const QString &path, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };

    Mp3Audio::CutResult cut;
    if (!audio.cut(removed, &cut, error))
        return false;
    const qint64 lengthMs = qint64(cut.sourceFrames.size()) * audio.samplesPerFrame() * 1000 / audio.sampleRate();
    const QByteArray tag = doc.renderTag(lengthMs);
    const QByteArray output = tag + QByteArrayView(cut.file).sliced(cut.id3v2Size).toByteArray();

    // Read the result back before touching the destination.
    Mp3Audio check;
    QString problem;
    if (!check.load(output, &problem) || check.frameCount() != cut.sourceFrames.size()
        || check.sampleRate() != audio.sampleRate() || check.channels() != audio.channels())
        return fail(QCoreApplication::translate("CutSaver", "The edited audio did not pass its check, so nothing was written."));

    // QSaveFile writes a temporary file alongside, then renames it over the target.
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(output) != output.size() || !file.commit())
        return fail(file.errorString());
    return true;
}

QString suggestCutPath(const QString &path)
{
    static const QRegularExpression suffix(QStringLiteral(R"( \(edited(?: \d+)?\)$)"));
    const QFileInfo info(path);
    const QString base = info.completeBaseName().remove(suffix);
    const QDir dir = info.dir();
    QString candidate = dir.filePath(base + QStringLiteral(" (edited).mp3"));
    for (int i = 2; QFileInfo::exists(candidate); ++i)
        candidate = dir.filePath(QStringLiteral("%1 (edited %2).mp3").arg(base).arg(i));
    return candidate;
}
