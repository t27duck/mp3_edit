// Round-trip tests for TagDocument. Usage: tagdocument_test <v23-with-cover.mp3> <no-tag.mp3> <image.png>
#include "../src/tagdocument.h"
#include "../src/tagutil.h"

#include <QFile>
#include <QFileInfo>
#include <QVariant>
#include <QGuiApplication>
#include <QTemporaryDir>

#include <attachedpictureframe.h>
#include <id3v1tag.h>
#include <id3v2header.h>
#include <id3v2tag.h>
#include <mpegfile.h>

#include <cstdio>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)
#define CHECK_EQ(a, b) do { const auto va = (a); const auto vb = (b); if (va != vb) { \
    std::fprintf(stderr, "FAIL %s:%d: %s == %s\n  got:      %s\n  expected: %s\n", __FILE__, __LINE__, #a, #b, \
        qPrintable(QVariant(va).toString()), qPrintable(QVariant(vb).toString())); ++failures; } } while (0)

static QString copyTo(const QTemporaryDir &dir, const QString &src, const QString &name)
{
    const QString dst = dir.filePath(name);
    QFile::copy(src, dst);
    QFile::setPermissions(dst, QFile::ReadOwner | QFile::WriteOwner);
    return dst;
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    if (argc != 4) {
        std::fprintf(stderr, "usage: %s tagged.mp3 untagged.mp3 image.png\n", argv[0]);
        return 2;
    }
    QTemporaryDir tmp;
    QFile img(QString::fromLocal8Bit(argv[3]));
    CHECK(img.open(QIODevice::ReadOnly));
    const QByteArray png = img.readAll();

    // --- Tagged v2.3 file with a cover and an ID3v1 tag ---
    {
        const QString path = copyTo(tmp, QString::fromLocal8Bit(argv[1]), QStringLiteral("a.mp3"));
        QByteArray v1Before;
        {
            QFile f(path); CHECK(f.open(QIODevice::ReadOnly)); f.seek(f.size() - 128); v1Before = f.read(128);
            CHECK(v1Before.startsWith("TAG"));
        }

        TagDocument doc;
        QString err;
        CHECK(doc.open(path, &err));
        CHECK_EQ(doc.text("TIT2"), QStringLiteral("Original Title"));
        CHECK_EQ(doc.text("TPE1"), QStringLiteral("Ärtist"));
        CHECK_EQ(doc.text("TRCK"), QStringLiteral("3/12"));
        CHECK(doc.frontCover() != nullptr);
        CHECK_EQ(doc.audioInfo().tagVersion, QStringLiteral("ID3v2.3"));
        CHECK(!doc.audioInfo().id3v1.isEmpty());
        CHECK(doc.audioInfo().summary.contains(QStringLiteral(" · VBR · "))); // LAME -q:a 2
        CHECK(!doc.isModified());

        doc.setText("TIT2", QStringLiteral("New Title ♫"));
        doc.setText("TPE2", QStringLiteral("Various"));
        doc.setText("TPOS", QStringLiteral("1/2"));
        doc.setText("TCON", QStringLiteral("Shoegaze"));
        doc.setComment(QStringLiteral("line one\nline two"));
        doc.setFrontCover(png, QStringLiteral("image/png"));
        doc.addPicture(png, QStringLiteral("image/png"), TagLib::ID3v2::AttachedPictureFrame::BackCover);
        CHECK(doc.isModified());
        CHECK(doc.save(&err));
        CHECK(!doc.isModified());

        // Reopen fresh and verify.
        TagDocument again;
        CHECK(again.open(path, &err));
        CHECK_EQ(again.audioInfo().tagVersion, QStringLiteral("ID3v2.4"));
        CHECK_EQ(again.text("TIT2"), QStringLiteral("New Title ♫"));
        CHECK_EQ(again.text("TPE1"), QStringLiteral("Ärtist"));
        CHECK_EQ(again.text("TPE2"), QStringLiteral("Various"));
        CHECK_EQ(again.text("TPOS"), QStringLiteral("1/2"));
        CHECK_EQ(again.text("TCON"), QStringLiteral("Shoegaze"));
        CHECK_EQ(again.comment(), QStringLiteral("line one\nline two"));
        CHECK(again.frontCover() != nullptr);
        CHECK(tagutil::toQBytes(again.frontCover()->picture()) == png);
        CHECK_EQ(tagutil::toQ(again.frontCover()->mimeType()), QStringLiteral("image/png"));
        CHECK_EQ(again.otherPictures().size(), 1);

        // Unknown frame written by ffmpeg (TSSE) must survive.
        CHECK(!again.text("TSSE").isEmpty());

        // ID3v1 must be byte-identical.
        QFile f(path); CHECK(f.open(QIODevice::ReadOnly)); f.seek(f.size() - 128);
        CHECK(f.read(128) == v1Before);

        // Clearing fields removes frames; removing cover works.
        again.setText("TPE2", QString());
        again.removeFrame(again.frontCover());
        CHECK(again.save(&err));
        TagDocument third;
        CHECK(third.open(path, &err));
        CHECK(third.tag()->frameListMap()["TPE2"].isEmpty());
        CHECK(third.frontCover() == nullptr);
        CHECK_EQ(third.otherPictures().size(), 1);
    }

    // --- Untagged file ---
    {
        const QString path = copyTo(tmp, QString::fromLocal8Bit(argv[2]), QStringLiteral("b.mp3"));
        const qint64 sizeBefore = QFileInfo(path).size();
        TagDocument doc;
        QString err;
        CHECK(doc.open(path, &err));
        CHECK_EQ(doc.audioInfo().tagVersion, QStringLiteral("no ID3v2 tag"));
        CHECK(doc.audioInfo().id3v1.isEmpty());
        CHECK(!doc.audioInfo().summary.isEmpty());
        std::printf("audio info: %s\n", qPrintable(doc.audioInfo().summary));
        doc.setText("TIT2", QStringLiteral("Fresh"));
        CHECK(doc.save(&err));
        TagDocument again;
        CHECK(again.open(path, &err));
        CHECK_EQ(again.text("TIT2"), QStringLiteral("Fresh"));
        CHECK_EQ(again.audioInfo().tagVersion, QStringLiteral("ID3v2.4"));
        CHECK(again.audioInfo().id3v1.isEmpty()); // no v1 tag was invented
        CHECK(QFileInfo(path).size() > sizeBefore);
    }

    // --- Non-MP3 file ---
    {
        TagDocument doc;
        QString err;
        CHECK(!doc.open(QString::fromLocal8Bit(argv[3]), &err));
        CHECK(!err.isEmpty());
    }

    // --- Helpers ---
    CHECK_EQ(tagutil::resolveGenre(QStringLiteral("17")), QStringLiteral("Rock"));
    CHECK_EQ(tagutil::resolveGenre(QStringLiteral("(17)")), QStringLiteral("Rock"));
    CHECK_EQ(tagutil::resolveGenre(QStringLiteral("(17)Indie Rock")), QStringLiteral("Indie Rock"));
    CHECK_EQ(tagutil::resolveGenre(QStringLiteral("Jazz")), QStringLiteral("Jazz"));
    CHECK_EQ(tagutil::sniffImageMime(png), QStringLiteral("image/png"));

    std::printf(failures ? "%d FAILURE(S)\n" : "all tests passed\n", failures);
    return failures ? 1 : 0;
}
