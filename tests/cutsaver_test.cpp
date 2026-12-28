// Tests saving cuts with tag edits. Usage: cutsaver_test <tagged.mp3> <untagged.mp3>
#include "../src/cutsaver.h"
#include "../src/tagdocument.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QTemporaryDir>

#include <id3v2tag.h>
#include <unknownframe.h>

#include <cstdio>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static QByteArray read(const QString &path)
{
    QFile f(path);
    CHECK(f.open(QIODevice::ReadOnly));
    return f.readAll();
}

static QString copyTo(const QTemporaryDir &dir, const char *src, const char *name)
{
    const QString dst = dir.filePath(QString::fromLatin1(name));
    CHECK(QFile::copy(QString::fromLocal8Bit(src), dst));
    QFile::setPermissions(dst, QFile::ReadOwner | QFile::WriteOwner);
    return dst;
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s tagged.mp3 untagged.mp3\n", argv[0]);
        return 2;
    }
    QTemporaryDir tmp;
    QString err;
    const QList<FrameRange> removed{{0, 10}, {50, 90}};

    // --- Tagged file with pending edits, saved to a new file ---
    const QString path = copyTo(tmp, argv[1], "a.mp3");
    const QByteArray before = read(path);
    TagDocument doc;
    Mp3Audio audio;
    CHECK(doc.open(path, &err) && audio.load(before, &err));
    CHECK(doc.timedFrames().isEmpty());
    doc.setText("TIT2", QStringLiteral("Edited ♫"));
    doc.setText("TLEN", QStringLiteral("5000"));
    doc.tag()->addFrame(new TagLib::ID3v2::UnknownFrame(TagLib::ByteVector("ETCO\0\0\0\2\0\0\1\2", 12)));
    CHECK(doc.timedFrames() == QStringList{QStringLiteral("ETCO")});

    const QString out = suggestCutPath(path);
    CHECK(out == tmp.filePath(QStringLiteral("a (edited).mp3")));
    CHECK(saveCutFile(doc, audio, removed, out, &err));
    CHECK(read(path) == before);
    CHECK(doc.isModified() && doc.text("TLEN") == QLatin1String("5000")); // document untouched
    CHECK(suggestCutPath(path) == tmp.filePath(QStringLiteral("a (edited 2).mp3")));
    CHECK(suggestCutPath(out) == tmp.filePath(QStringLiteral("a (edited 2).mp3")));

    {
        TagDocument saved;
        Mp3Audio cut;
        const QByteArray data = read(out);
        CHECK(saved.open(out, &err) && cut.load(data, &err));
        CHECK(cut.frameCount() == audio.frameCount() - 50);
        CHECK(saved.audioInfo().tagVersion == QLatin1String("ID3v2.4"));
        CHECK(saved.text("TIT2") == QStringLiteral("Edited ♫"));
        CHECK(saved.text("TPE1") == QStringLiteral("Ärtist"));
        CHECK(!saved.text("TSSE").isEmpty());
        CHECK(saved.frontCover() != nullptr);
        CHECK(qAbs(saved.text("TLEN").toLongLong() - cut.durationMs()) <= 1);
        CHECK(saved.timedFrames().size() == 1);
        CHECK(data.right(128) == before.right(128) && data.right(128).startsWith("TAG")); // ID3v1
        CHECK(data.count("ID3\x04") == 1);
    }

    // --- Failures leave the destination alone ---
    CHECK(!saveCutFile(doc, audio, {{0, audio.frameCount()}}, out, &err));
    CHECK(read(out).size() > 0 && !err.isEmpty());
    err.clear();
    CHECK(!saveCutFile(doc, audio, removed, tmp.filePath(QStringLiteral("missing/x.mp3")), &err));
    CHECK(!err.isEmpty());
    CHECK(QDir(tmp.path()).mkdir(QStringLiteral("locked")));
    const QString locked = tmp.filePath(QStringLiteral("locked"));
    CHECK(QFile::copy(path, locked + QStringLiteral("/a.mp3")));
    QFile::setPermissions(locked, QFile::ReadOwner | QFile::ExeOwner);
    CHECK(!saveCutFile(doc, audio, removed, locked + QStringLiteral("/a.mp3"), &err));
    CHECK(read(locked + QStringLiteral("/a.mp3")) == before);
    QFile::setPermissions(locked, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

    // --- Over the original, through a symlink, keeping its permissions ---
    const QString link = tmp.filePath(QStringLiteral("link.mp3"));
    CHECK(QFile::link(path, link));
    CHECK(saveCutFile(doc, audio, removed, link, &err));
    CHECK(QFileInfo(link).isSymLink());
    CHECK(read(path) == read(out));
    CHECK((QFileInfo(path).permissions() & (QFile::ReadGroup | QFile::ReadOther)) == 0);
    CHECK(doc.open(path, &err) && !doc.isModified());
    CHECK(QDir(tmp.path()).entryList(QDir::Files | QDir::Hidden).size() == 3); // no leftovers

    // --- Untagged file: no tag is invented ---
    {
        const QString plain = copyTo(tmp, argv[2], "b.mp3");
        TagDocument d;
        Mp3Audio a;
        CHECK(d.open(plain, &err) && a.load(read(plain), &err));
        CHECK(saveCutFile(d, a, {{5, 9}}, plain, &err));
        CHECK(static_cast<unsigned char>(read(plain).at(0)) == 0xFF);
        d.setText("TIT2", QStringLiteral("Fresh"));
        CHECK(saveCutFile(d, a, {{5, 9}}, plain, &err));
        CHECK(d.open(plain, &err) && d.text("TIT2") == QLatin1String("Fresh"));
    }

    std::printf(failures ? "%d FAILURE(S)\n" : "all tests passed\n", failures);
    return failures ? 1 : 0;
}
