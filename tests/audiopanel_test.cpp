// Drives the Audio tab offscreen. Usage: audiopanel_test <file.mp3> <not-an-mp3>
// With MP3EDIT_KEEP=<dir> set, a screenshot is written there.
#include "../src/audiopanel.h"
#include "../src/tagutil.h"
#include "../src/waveformview.h"

#include <QAction>
#include <QApplication>
#include <QLineEdit>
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

    // Pausing a load midway and resuming; replacing a file midway.
    loaded.clear();
    panel.setFile(path);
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
