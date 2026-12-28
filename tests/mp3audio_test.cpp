// Tests for lossless cutting. Usage: mp3audio_test <file.mp3>...
// Fixtures come from tests/make-audio-fixtures.sh. With MP3EDIT_KEEP=<dir> set,
// the cut files are also written there for checking with other decoders.
#include "../src/mp3audio.h"

#include <QFile>
#include <QFileInfo>

#include <cstdio>
#include <cstring>
#include <vector>

#define MINIMP3_IMPLEMENTATION
#include "../third_party/minimp3/minimp3.h"

static int failures = 0;
static QString context;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d [%s]: %s\n", __FILE__, __LINE__, qPrintable(context), #cond); ++failures; } } while (0)

using Pcm = std::vector<std::vector<mp3d_sample_t>>;

// Decodes frame by frame. minimp3 yields no samples when a frame's data is missing.
static Pcm decode(const QByteArray &file, const QList<Mp3Audio::Frame> &frames, int *bad)
{
    mp3dec_t dec;
    mp3dec_init(&dec);
    Pcm pcm;
    *bad = 0;
    for (const auto &f : frames) {
        mp3d_sample_t buffer[MINIMP3_MAX_SAMPLES_PER_FRAME];
        mp3dec_frame_info_t info;
        const auto *p = reinterpret_cast<const uint8_t *>(file.constData()) + f.offset;
        const int n = mp3dec_decode_frame(&dec, p, f.size, buffer, &info);
        if (n == 0)
            ++*bad;
        pcm.emplace_back(buffer, buffer + n * info.channels);
    }
    return pcm;
}

// Number of undecodable frames if frames are simply dropped, with no repair.
static int naiveBadFrames(const Mp3Audio &a, const FrameRange &r)
{
    QList<Mp3Audio::Frame> kept = a.frames();
    kept.remove(r.begin, r.end - r.begin);
    int bad = 0;
    decode(a.file(), kept, &bad);
    return bad;
}

struct Totals { int joins = 0, naiveBad = 0, silent = 0, enlarged = 0; };

static void checkCut(const Mp3Audio &a, const Pcm &original, const QList<FrameRange> &removed, Totals *t)
{
    QList<int> expected;
    for (int i = 0; i < a.frameCount(); ++i) {
        bool gone = false;
        for (const auto &r : removed)
            gone = gone || (i >= r.begin && i < r.end);
        if (!gone)
            expected.append(i);
    }

    Mp3Audio::CutResult result;
    QString error;
    CHECK(a.cut(removed, &result, &error));
    QList<int> sources = result.sourceFrames;
    t->silent += sources.count(-1);
    t->enlarged += result.enlargedFrames;
    CHECK(sources.count(-1) <= removed.size());
    sources.removeAll(-1);
    CHECK(sources == expected);

    Mp3Audio b;
    CHECK(b.load(result.file, &error));
    CHECK(b.frameCount() == result.sourceFrames.size());
    if (b.frameCount() != result.sourceFrames.size())
        return;

    int bad = 0;
    const Pcm pcm = decode(b.file(), b.frames(), &bad);
    CHECK(bad == 0);

    // Decoder state (MDCT overlap, synthesis filter) spans up to two granules, so
    // the frames right after a join differ; all later ones must match exactly.
    const int settle = a.samplesPerFrame() == 1152 ? 1 : 2;
    int run = 0, mismatches = 0;
    for (int i = 0; i < b.frameCount(); ++i) {
        const int s = result.sourceFrames[i];
        const int before = i ? result.sourceFrames[i - 1] : -1;
        run = (s >= 0 && before == s - 1) ? run + 1 : 0;
        if (s >= 0 && run >= settle && pcm[i] != original[s])
            ++mismatches;
    }
    CHECK(mismatches == 0);

    // Cutting the output again with nothing removed must be stable.
    Mp3Audio::CutResult again;
    CHECK(b.cut({}, &again, &error));
    CHECK(again.file == result.file);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s file.mp3...\n", argv[0]);
        return 2;
    }
    const QString keep = qEnvironmentVariable("MP3EDIT_KEEP");
    int naiveTotal = 0;

    for (int arg = 1; arg < argc; ++arg) {
        const QString path = QString::fromLocal8Bit(argv[arg]);
        context = QFileInfo(path).fileName();
        QFile f(path);
        CHECK(f.open(QIODevice::ReadOnly));
        const QByteArray file = f.readAll();
        Mp3Audio a;
        QString error;
        CHECK(a.load(file, &error));
        const int n = a.frameCount();
        CHECK(n > 60);
        if (n <= 60)
            continue;
        int bad = 0;
        const Pcm original = decode(file, a.frames(), &bad);
        CHECK(bad == 0);

        Totals t;
        checkCut(a, original, {}, &t);
        checkCut(a, original, {{0, 20}}, &t);
        checkCut(a, original, {{n - 20, n}}, &t);
        checkCut(a, original, {{10, 20}, {30, 31}, {40, 50}, {45, 52}}, &t);
        checkCut(a, original, {{0, 5}, {6, 8}, {9, 12}, {n - 3, n}}, &t);
        checkCut(a, original, {{1, n}}, &t);
        for (int start = 1; start + 7 < n; ++start) {
            checkCut(a, original, {{start, start + 7}}, &t);
            ++t.joins;
            t.naiveBad += naiveBadFrames(a, {start, start + 7}) > 0;
        }
        naiveTotal += t.naiveBad;

        // Tags at both ends survive byte for byte.
        Mp3Audio::CutResult r;
        const QByteArray id3 = QByteArray("ID3\x04\x00\x00\x00\x00\x00\x05", 10) + "hello";
        QByteArray footer = QByteArray("APETAGEX") + QByteArray("\xD0\x07\0\0\x28\0\0\0\0\0\0\0\0\0\0\0", 16) + QByteArray(8, '\0');
        const QByteArray tail = QByteArray("itemdata") + footer + "TAG" + QByteArray(125, 'x');
        const auto &first = a.frames().first();
        const auto &last = a.frames().last();
        const QByteArray body = file.mid(first.offset, last.offset + last.size - first.offset);
        Mp3Audio tagged;
        CHECK(tagged.load(id3 + body + tail, &error));
        CHECK(tagged.frameCount() == n);
        CHECK(tagged.cut({{5, 25}}, &r, &error));
        CHECK(r.file.startsWith(id3 + QByteArray("\xFF", 1)));
        CHECK(r.file.endsWith(tail));
        CHECK(r.file.count("itemdata") == 1);

        // Removing everything is refused; damaged input doesn't crash.
        CHECK(!a.cut({{0, n}}, &r, &error));
        Mp3Audio damaged;
        CHECK(!damaged.load(file.left(2), &error));
        CHECK(!damaged.load(QByteArray(100000, '\0'), &error));
        CHECK(damaged.load(file.left(file.size() * 2 / 3 + 1), &error));
        QByteArray junk = file;
        junk.insert(a.frames()[n / 2].offset, QByteArray(300, 'j'));
        CHECK(damaged.load(junk, &error));
        CHECK(damaged.cut({{3, 9}}, &r, &error));
        junk = file;
        for (qsizetype i = 0; i < junk.size(); i += 97)
            junk[i] = static_cast<char>(i * 31);
        if (damaged.load(junk, &error))
            damaged.cut({{3, 9}}, &r, &error);

        if (!keep.isEmpty()) {
            CHECK(a.cut({{0, 11}, {n / 3, n / 2}}, &r, &error));
            QFile o(keep + QLatin1String("/cut-") + context);
            CHECK(o.open(QIODevice::WriteOnly) && o.write(r.file) == r.file.size());
            std::printf("  wrote %s: %lld frames\n", qPrintable(o.fileName()), static_cast<long long>(r.sourceFrames.size()));
        }
        std::printf("%-22s %4d frames %d Hz %d ch | %d joins, %d would break if unrepaired; %d enlarged, %d silent inserted\n",
                    qPrintable(context), n, a.sampleRate(), a.channels(), t.joins, t.naiveBad, t.enlarged, t.silent);
    }
    context.clear();
    CHECK(naiveTotal > 0); // otherwise the fixtures don't exercise the bit reservoir

    std::printf(failures ? "%d FAILURE(S)\n" : "all tests passed\n", failures);
    return failures ? 1 : 0;
}
