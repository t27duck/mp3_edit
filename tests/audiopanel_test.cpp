// Drives the Audio tab offscreen. Usage: audiopanel_test <file.mp3> <not-an-mp3>
// The MP3 needs at least 180 frames (about 5 seconds).
// With MP3EDIT_KEEP=<dir> set, a screenshot is written there.
#include "../src/audiopanel.h"
#include "../src/audioplayer.h"
#include "../src/pcmsource.h"
#include "../src/tagutil.h"
#include "../src/waveformview.h"

#include <QAction>
#include <QApplication>
#include <QLineEdit>
#include <QScreen>
#include <QMediaDevices>
#include <QAudioDevice>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTest>

#include <cstdio>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static bool same(const QList<FrameRange> &a, const QList<FrameRange> &b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](const FrameRange &x, const FrameRange &y) { return x.begin == y.begin && x.end == y.end; });
}

static void testCutList()
{
    CutList c;
    c.reset(100);
    CHECK(!c.remove({5, 5}) && !c.remove({0, 100}) && !c.canUndo());
    CHECK(c.remove({10, 20}) && c.remove({30, 40}));
    CHECK(!c.canRemove({12, 18})); // already removed
    CHECK(c.remove({20, 25}));     // adjacent ranges merge
    CHECK(same(c.removed(), {{10, 25}, {30, 40}}));
    CHECK(c.keepOnly({5, 50}));
    CHECK(same(c.removed(), {{0, 5}, {10, 25}, {30, 40}, {50, 100}}));
    CHECK(c.keptFrames() == 20);
    CHECK(!c.canKeepOnly({10, 25})); // nothing would remain
    c.undo();
    c.undo();
    CHECK(same(c.removed(), {{10, 20}, {30, 40}}) && c.canRedo());
    c.redo();
    CHECK(same(c.removed(), {{10, 25}, {30, 40}}));
    CHECK(c.remove({90, 200}) && !c.canRedo()); // clamped; a new edit clears redo
    CHECK(c.keptFrames() == 65);
}

static void testTimestamps()
{
    using namespace tagutil;
    CHECK(formatTimestamp(0) == QLatin1String("0:00.000"));
    CHECK(formatTimestamp(83045) == QLatin1String("1:23.045"));
    CHECK(formatTimestamp(3723004) == QLatin1String("1:02:03.004"));
    CHECK(parseTimestamp(QStringLiteral("1:02:03.004")) == 3723004);
    CHECK(parseTimestamp(QStringLiteral(" 1:23.5 ")) == 83500);
    CHECK(parseTimestamp(QStringLiteral("90")) == 90000);
    for (const char *bad : {"", "abc", "1:", "-3", "1:75", "1:2:3:4", "nan", "1e3", "999999999999"})
        CHECK(parseTimestamp(QString::fromLatin1(bad)) == -1);
}

// Playing with cuts must give exactly the samples of the uncut audio, minus the cuts.
static void testPcmSource(const Mp3Audio &a)
{
    const int n = a.frameCount();
    const qsizetype size = qsizetype(a.samplesPerFrame()) * a.channels() * 2;
    PcmSource whole(a, {}, {0, n});
    const QByteArray all = whole.readAll();
    CHECK(all.size() == size * n && whole.isFinished());

    const QList<FrameRange> removed{{0, 7}, {30, 45}, {46, 60}, {n - 5, n}};
    QByteArray expected;
    QList<int> order;
    for (int i = 0; i < n; ++i) {
        if (PcmSource::nextKept(removed, i) == i) {
            expected += all.mid(i * size, size);
            order << i;
        }
    }
    PcmSource cut(a, removed, {0, n});
    QByteArray got;
    while (!cut.isFinished()) {
        const QByteArray part = cut.read(1000); // not a whole number of frames
        if (part.isEmpty())
            break;
        got += part;
    }
    CHECK(got == expected);
    for (int i = 0; i < order.size(); ++i)
        CHECK(cut.frameAtOutput(qint64(i) * a.samplesPerFrame() + 5) == order[i]);

    // Starting anywhere is exact too, and a cut made midway applies from there on.
    for (int from = 0; from < n - 3; ++from) {
        PcmSource s(a, {}, {from, from + 3});
        CHECK(s.readAll() == all.mid(from * size, 3 * size));
    }
    PcmSource live(a, {}, {10, 30});
    got = live.read(size * 5);
    live.setRemoved({{12, 25}});
    got += live.readAll();
    CHECK(got == all.mid(10 * size, 5 * size) + all.mid(25 * size, 5 * size));
    PcmSource none(a, {{5, 20}}, {6, 12});
    CHECK(none.readAll().isEmpty() && none.isFinished());
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s file.mp3 not-an-mp3\n", argv[0]);
        return 2;
    }
    testCutList();
    testTimestamps();

    AudioPanel panel;
    QSignalSpy loaded(&panel, &AudioPanel::loadingFinished);
    const QString path = QString::fromLocal8Bit(argv[1]);
    panel.setFile(path);
    CHECK(!panel.isReady());
    panel.resize(900, 450);
    panel.show();
    CHECK(loaded.wait(20000));
    CHECK(panel.isReady());
    if (!panel.isReady())
        return 1;

    testPcmSource(panel.audio());

    auto *wave = panel.findChild<WaveformView *>();
    const auto edits = panel.findChildren<QLineEdit *>();
    QLineEdit *start = edits.value(0), *end = edits.value(1);
    const auto action = [&](const char *text) {
        for (QAction *a : panel.actions()) {
            if (a->text() == QLatin1String(text))
                return a;
        }
        qFatal("no action %s", text);
    };
    const auto drag = [&](int from, int to) {
        const int y = wave->viewport()->height() / 2;
        QTest::mousePress(wave->viewport(), Qt::LeftButton, {}, {wave->xForFrame(from), y});
        QTest::mouseMove(wave->viewport(), {wave->xForFrame((from + to) / 2), y});
        QTest::mouseMove(wave->viewport(), {wave->xForFrame(to), y});
        QTest::mouseRelease(wave->viewport(), Qt::LeftButton, {}, {wave->xForFrame(to), y});
    };
    const auto selected = [&](int b, int e) { return wave->selection().begin == b && wave->selection().end == e; };
    const int n = panel.audio().frameCount();
    CHECK(wave->xForFrame(n) == wave->viewport()->width());
    CHECK(!action("Remove Selection")->isEnabled() && !action("Undo")->isEnabled());

    // Selecting forwards, backwards, by moving an edge, and past the ends.
    drag(20, 50);
    CHECK(selected(20, 50));
    CHECK(!start->text().isEmpty());
    drag(80, 60);
    CHECK(selected(60, 80));
    drag(80, 100);
    CHECK(selected(60, 100));
    drag(60, 110); // the start edge dragged across the end
    CHECK(selected(100, 110));
    QTest::mouseClick(wave->viewport(), Qt::LeftButton, {}, {wave->xForFrame(30), 80});
    CHECK(selected(0, 0));

    // Cutting with the keyboard, then undo and redo.
    drag(20, 50);
    wave->setFocus();
    QTest::keyClick(wave, Qt::Key_Delete);
    CHECK(same(panel.cuts().removed(), {{20, 50}}));
    CHECK(selected(0, 0));
    QTest::keyClick(wave, Qt::Key_Z, Qt::ControlModifier);
    CHECK(panel.cuts().isEmpty());
    action("Redo")->trigger();
    CHECK(same(panel.cuts().removed(), {{20, 50}}));

    // Typed times snap to frames; bad input is reverted.
    const auto type = [](QLineEdit *edit, const char *text) {
        edit->setFocus();
        edit->selectAll();
        QTest::keyClicks(edit, QString::fromLatin1(text));
        QTest::keyClick(edit, Qt::Key_Return);
    };
    type(start, "2");
    CHECK(wave->selection().end == n);
    type(end, "3.0");
    const double frameMs = panel.audio().samplesPerFrame() * 1000.0 / panel.audio().sampleRate();
    CHECK(selected(qRound(2000 / frameMs), qRound(3000 / frameMs)));
    const QString before = end->text();
    type(end, "oops");
    CHECK(end->text() == before);
    type(end, "1"); // before the start: one frame stays selected
    CHECK(wave->selection().end - wave->selection().begin == 1);
    QTest::keyClicks(end, QStringLiteral("9")); // Delete in a text field edits text
    QTest::keyClick(end, Qt::Key_Home);
    QTest::keyClick(end, Qt::Key_Delete);
    CHECK(same(panel.cuts().removed(), {{20, 50}}));

    // Zooming keeps selection by mouse accurate.
    wave->setFocus();
    for (int i = 0; i < 4; ++i)
        wave->zoomIn();
    CHECK(wave->horizontalScrollBar()->maximum() > 0);
    const int visible = n / 2;
    drag(visible, visible + 9);
    CHECK(selected(visible, visible + 9));
    wave->zoomToFit();
    CHECK(wave->horizontalScrollBar()->maximum() == 0);
    drag(130, 160);
    if (const QString keep = qEnvironmentVariable("MP3EDIT_KEEP"); !keep.isEmpty())
        CHECK(panel.grab().save(keep + QStringLiteral("/audiopanel.png")));
    action("Keep Only Selection")->trigger();
    CHECK(panel.cuts().keptFrames() == 30);

    // The arrow and ruler move the playhead and keep the selection.
    const auto dragPlayhead = [&](int from, int to, int y, bool release = true) {
        QTest::mousePress(wave->viewport(), Qt::LeftButton, {}, {wave->xForFrame(from), y});
        QTest::mouseMove(wave->viewport(), {wave->xForFrame((from + to) / 2), y});
        QTest::mouseMove(wave->viewport(), {wave->xForFrame(to), y});
        if (release)
            QTest::mouseRelease(wave->viewport(), Qt::LeftButton, {}, {wave->xForFrame(to), y});
    };
    drag(100, 140);
    wave->setPlayhead(20);
    const int arrow = wave->viewport()->fontMetrics().height() + 3;
    dragPlayhead(20, 60, arrow);
    CHECK(wave->playhead() == 60 && selected(100, 140));
    dragPlayhead(150, 100, 5); // anywhere on the ruler works
    CHECK(wave->playhead() == 100 && selected(100, 140));

    // Below the ruler, selections start from, end at, and are resized to the playhead.
    const auto dragX = [&](int from, int to) {
        QTest::mousePress(wave->viewport(), Qt::LeftButton, {}, {from, 100});
        QTest::mouseMove(wave->viewport(), {(from + to) / 2, 100});
        QTest::mouseMove(wave->viewport(), {to, 100});
        QTest::mouseRelease(wave->viewport(), Qt::LeftButton, {}, {to, 100});
    };
    const auto x = [&](int frame) { return wave->xForFrame(frame); };
    wave->setSelection({});
    dragX(x(100) + 6, x(130));
    CHECK(wave->playhead() == 100 && selected(100, 130));
    wave->setSelection({});
    dragX(x(100) - 6, x(70));
    CHECK(selected(70, 100));
    wave->setSelection({});
    dragX(x(60), x(100) - 6);
    CHECK(selected(60, 100));
    wave->setSelection({40, 80});
    dragX(x(80), x(100) + 6);
    CHECK(selected(40, 100));
    wave->setSelection({40, 99}); // an edge nearby doesn't get in the way
    dragX(x(100), x(130));
    CHECK(selected(100, 130) && wave->playhead() == 100);
    wave->setSelection({});
    QTest::mouseClick(wave->viewport(), Qt::LeftButton, {}, {x(101), 100});
    CHECK(wave->playhead() == 101); // clicks don't snap
    wave->setSelection({});

    // Moving the playhead leaves nothing behind: the screen must match a full repaint.
    // Only display scales other than 1 are prone to this, so also run with
    // QT_SCALE_FACTOR=1.25.
    const auto screenshot = [&] {
        QTest::qWait(5);
        return panel.screen()->grabWindow(panel.winId()).toImage();
    };
    for (int f = 10; f < 40; f += 3) {
        wave->setPlayhead(f);
        const QImage moved = screenshot();
        wave->viewport()->update();
        CHECK(!moved.isNull() && moved == screenshot());
    }

    // Playback, silently. Needs an audio device.
    if (QMediaDevices::defaultAudioOutput().isNull()) {
        std::printf("no audio device: playback not tested\n");
    } else {
        AudioPlayer *player = panel.player();
        player->setVolume(0);
        while (action("Undo")->isEnabled())
            action("Undo")->trigger();
        QSignalSpy finished(player, &AudioPlayer::finished);
        QSignalSpy moved(player, &AudioPlayer::positionChanged);
        drag(20, 60);
        action("Remove Selection")->trigger();
        drag(10, 70);
        QTest::keyClick(wave, Qt::Key_Space, Qt::ShiftModifier);
        CHECK(player->state() == AudioPlayer::Playing && action("Pause")->isEnabled());
        CHECK(finished.wait(10000));
        CHECK(player->state() == AudioPlayer::Stopped && wave->playhead() == 10);
        int last = 0;
        bool ordered = true, inCut = false;
        for (const auto &args : std::as_const(moved)) {
            const int f = args[0].toInt();
            ordered = ordered && f >= last;
            inCut = inCut || (f >= 20 && f < 60);
            last = f;
        }
        CHECK(ordered && !inCut && last >= 62 && last < 70);

        // Click to place the playhead, play, pause, resume, seek while playing, stop.
        const auto click = [&](int frame) {
            QTest::mouseClick(wave->viewport(), Qt::LeftButton, {}, {wave->xForFrame(frame), 80});
        };
        click(90);
        CHECK(wave->playhead() == 90 && player->state() == AudioPlayer::Stopped);
        QTest::keyClick(wave, Qt::Key_Space);
        CHECK(QTest::qWaitFor([&] { return wave->playhead() > 93; }, 5000));
        QTest::keyClick(wave, Qt::Key_Space);
        CHECK(player->state() == AudioPlayer::Paused);
        const int paused = wave->playhead();
        QTest::qWait(200);
        CHECK(wave->playhead() == paused);
        action("Play")->trigger();
        CHECK(QTest::qWaitFor([&] { return wave->playhead() > paused; }, 5000));
        click(5);
        CHECK(player->state() == AudioPlayer::Playing);
        CHECK(QTest::qWaitFor([&] { return wave->playhead() > 7 && wave->playhead() < 50; }, 5000));
        // While held, the playhead ignores playback; it carries on from the drop.
        dragPlayhead(5, 120, 5, false);
        QTest::qWait(200);
        CHECK(wave->playhead() == 120 && player->state() == AudioPlayer::Playing);
        QTest::mouseRelease(wave->viewport(), Qt::LeftButton, {}, {wave->xForFrame(120), 5});
        CHECK(player->range().begin == 120);
        CHECK(QTest::qWaitFor([&] { return wave->playhead() > 123; }, 5000));
        dragPlayhead(wave->playhead(), 5, 5);
        action("Stop")->trigger();
        CHECK(player->state() == AudioPlayer::Stopped && wave->playhead() == 5);

        // Pressing play at the very end starts over; changing file stops playback.
        wave->setPlayhead(n);
        action("Play")->trigger();
        CHECK(player->state() == AudioPlayer::Playing && player->range().begin == 0);
        if (const QString keep = qEnvironmentVariable("MP3EDIT_KEEP"); !keep.isEmpty()) {
            QTest::qWait(1200);
            CHECK(panel.grab().save(keep + QStringLiteral("/playing.png")));
        }
    }

    // Pausing a load midway and resuming; replacing a file midway.
    loaded.clear();
    panel.setFile(path);
    CHECK(panel.player()->state() == AudioPlayer::Stopped);
    panel.pauseLoading();
    CHECK(!panel.isReady());
    panel.resumeLoading();
    CHECK(loaded.wait(20000) && panel.isReady() && panel.cuts().isEmpty());
    panel.pauseLoading(); // no effect once loaded
    panel.resumeLoading();
    CHECK(panel.isReady());
    loaded.clear();
    panel.setFile(path);
    panel.setFile(QString::fromLocal8Bit(argv[2]));
    CHECK(loaded.wait(20000) && !panel.isReady() && loaded.size() == 1);
    panel.setFile(path); // destroyed while loading

    std::printf(failures ? "%d FAILURE(S)\n" : "all tests passed\n", failures);
    return failures ? 1 : 0;
}
