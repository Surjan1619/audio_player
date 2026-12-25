// Tests for the island: views, hovering, clicks, dragging and hiding.
// Runs on the "offscreen" platform: no window appears and the real settings are not touched.

#include "island/Effects.h"
#include "island/Island.h"
#include "platform/TopBarController.h"

#include <QApplication>
#include <QMouseEvent>
#include <QScreen>
#include <QSettings>
#include <QSignalSpy>
#include <QPainter>
#include <QTest>
#include <QWheelEvent>

using View = Island::View;

class TestIsland : public QObject
{
    Q_OBJECT

    std::unique_ptr<TopBarController> place;
    std::unique_ptr<Island> island;

    static IslandState playing()
    {
        IslandState s;
        s.hasPlayback = s.isPlaying = true;
        s.trackId = "t1";
        s.title = "Song";
        s.artists = "Artist";
        s.durationMs = 200000;
        s.progressMs = 10000;
        s.volume = 50;
        s.like = IslandState::Like::No;
        s.queue = { { "Next", "Artist" }, { "Later", "Artist" } };
        s.devices = { { "a", "Laptop", true }, { "b", "Phone", false } };
        return s;
    }

    // Sends a mouse event at a point relative to the capsule's top left corner.
    void mouse(QEvent::Type type, QPointF inCapsule, Qt::MouseButton button = Qt::NoButton)
    {
        const QPointF pos = island->capsuleRect().topLeft() + inCapsule;
        mouseAt(type, pos, island->mapToGlobal(pos), button);
    }
    void mouseAt(QEvent::Type type, QPointF pos, QPointF global, Qt::MouseButton button)
    {
        QMouseEvent e(type, pos, global, button, type == QEvent::MouseButtonRelease ? Qt::NoButton : button,
                      Qt::NoModifier);
        QCoreApplication::sendEvent(island.get(), &e);
    }
    void click(QPointF inCapsule)
    {
        mouse(QEvent::MouseButtonPress, inCapsule, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, inCapsule, Qt::LeftButton);
    }
    void openFull()
    {
        QTRY_COMPARE(island->view(), View::Compact);
        settle();
        mouse(QEvent::MouseMove, { 100, 20 });
        QTRY_COMPARE(island->view(), View::Full);
        settle();
        QCOMPARE(island->capsuleRect().size(), QSizeF(500, 196));
    }
    void drag(QPoint by)
    {
        const QPointF pos = island->capsuleRect().center();
        const QPointF global = island->mapToGlobal(pos);
        mouseAt(QEvent::MouseButtonPress, pos, global, Qt::LeftButton);
        mouseAt(QEvent::MouseMove, pos, global + QPointF(by) / 2, Qt::LeftButton);
        mouseAt(QEvent::MouseMove, pos, global + QPointF(by), Qt::LeftButton);
        mouseAt(QEvent::MouseButtonRelease, pos, global + QPointF(by), Qt::LeftButton);
        settle();
    }
    int capsuleTop() const { return island->y() + int(island->capsuleRect().top()); }
    void settle() { QTRY_VERIFY(!moving()); }
    // Waits until the capsule has stopped changing its size.
    bool moving()
    {
        const QSizeF before = island->capsuleRect().size();
        QTest::qWait(60);
        return island->capsuleRect().size() != before;
    }
    int capsuleCenterX() const { return qRound(island->x() + island->capsuleRect().center().x()); }

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName("surplay-test");
        QCoreApplication::setApplicationName("surplay-test");
    }
    void init()
    {
        QSettings().clear();
        place = std::make_unique<TopBarController>();
        island = std::make_unique<Island>(*place);
        island->show();
        settle();
    }
    void cleanup()
    {
        island.reset();
        place.reset();
        QSettings().clear();
    }

    void peeksOnTrackChange()
    {
        island->setState(playing());
        QCOMPARE(island->view(), View::Peek);
        QTRY_COMPARE_WITH_TIMEOUT(island->view(), View::Compact, 5000);
    }

    // The cursor in the transparent margin must not open the island, and neither must passing by.
    void opensOnlyOnTheCapsule()
    {
        mouse(QEvent::MouseMove, { -5, 20 });
        QTest::qWait(400);
        QCOMPARE(island->view(), View::Compact);

        mouse(QEvent::MouseMove, { 100, 20 });
        QTest::qWait(50);
        mouse(QEvent::MouseMove, { -5, 20 });
        QTest::qWait(400);
        QCOMPARE(island->view(), View::Compact);

        openFull();
        mouse(QEvent::MouseMove, { -5, 20 });
        QTRY_COMPARE(island->view(), View::Compact);
    }

    void buttons()
    {
        island->setState(playing());
        QTRY_COMPARE_WITH_TIMEOUT(island->view(), View::Compact, 5000);
        openFull();
        QSignalSpy play(island.get(), &Island::playPauseRequested), next(island.get(), &Island::nextRequested),
            previous(island.get(), &Island::previousRequested), shuffle(island.get(), &Island::shuffleRequested),
            repeat(island.get(), &Island::repeatRequested), seek(island.get(), &Island::seekRequested),
            volume(island.get(), &Island::volumeRequested), needed(island.get(), &Island::devicesNeeded),
            device(island.get(), &Island::deviceRequested);
        click({ 311, 157 });
        click({ 367, 157 });
        click({ 255, 157 });
        click({ 209, 157 });
        click({ 413, 157 });
        QCOMPARE(play.size(), 1);
        QCOMPARE(next.size(), 1);
        QCOMPARE(previous.size(), 1);
        QCOMPARE(shuffle.size(), 1);
        QCOMPARE(repeat.size(), 1);

        click({ 140 + 171, 96 });   // the middle of the progress bar
        QCOMPARE(seek.size(), 1);
        QCOMPARE(seek[0][0].toInt(), 100000);
        QVERIFY(island->progressMs() >= 100000);
        click({ 396 + 43, 71 });    // the middle of the volume bar
        QCOMPARE(volume.size(), 1);
        QCOMPARE(volume[0][0].toInt(), 50);

        click({ 200, 71 });         // the device chip, then the second row
        QCOMPARE(needed.size(), 1);
        settle();
        QVERIFY(island->capsuleRect().height() > 250);
        click({ 200, 196 - 4 + 34 + 17 });
        QCOMPARE(device.size(), 1);
        QCOMPARE(device[0][0].toString(), QString("b"));
        settle();
        QCOMPARE(island->capsuleRect().height(), 196.0);
    }

    void likeCoverQueueAndSleep()
    {
        island->setState(playing());
        QTRY_COMPARE_WITH_TIMEOUT(island->view(), View::Compact, 5000);
        openFull();
        QSignalSpy like(island.get(), &Island::likeRequested), open(island.get(), &Island::openRequested),
            queue(island.get(), &Island::queueNeeded), sleep(island.get(), &Island::sleepRequested),
            volume(island.get(), &Island::volumeRequested);
        click({ 468, 30 });
        QCOMPARE(like.size(), 1);
        click({ 70, 70 });
        QCOMPARE(open.size(), 1);

        click({ 380, 71 });   // mute, then back to the old volume
        click({ 380, 71 });
        QCOMPARE(volume.size(), 2);
        QCOMPARE(volume[0][0].toInt(), 0);
        QCOMPARE(volume[1][0].toInt(), 50);

        click({ 46, 157 });
        QCOMPARE(queue.size(), 1);
        QVERIFY(island->isQueueOpen());
        settle();
        QCOMPARE(island->capsuleRect().height(), 196.0 + 2 * 34 + 14);
        click({ 200, 210 });  // the list is only for looking
        QVERIFY(island->isQueueOpen());

        click({ 94, 157 });   // from one panel straight to another
        settle();
        QCOMPARE(island->capsuleRect().height(), 196.0 + 5 * 34 + 14);
        click({ 200, 192 + 3 * 34 + 17 });
        QCOMPARE(sleep.size(), 1);
        QCOMPARE(sleep[0][0].toInt(), Island::kSleepAtTrackEnd);
    }

    // The wheel over the progress bar seeks, once, after it has stopped turning.
    void wheelSeeksOverTheProgressBar()
    {
        island->setState(playing());
        QTRY_COMPARE_WITH_TIMEOUT(island->view(), View::Compact, 5000);
        openFull();
        QSignalSpy seek(island.get(), &Island::seekRequested), volume(island.get(), &Island::volumeRequested);
        const QPointF pos = island->capsuleRect().topLeft() + QPointF(300, 96);
        mouse(QEvent::MouseMove, { 300, 96 });
        for (int i = 0; i < 3; ++i) {
            QWheelEvent e(pos, island->mapToGlobal(pos), {}, { 0, 120 }, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(island.get(), &e);
        }
        QTRY_COMPARE(seek.size(), 1);
        QVERIFY(seek[0][0].toInt() >= 25000 && seek[0][0].toInt() < 40000);
        QTest::qWait(500);
        QCOMPARE(seek.size(), 1);
        QVERIFY(volume.isEmpty());
    }

    // Resizing the window makes it blink on a composited desktop.
    void windowKeepsItsSize()
    {
        island->setState(playing());
        QTRY_COMPARE_WITH_TIMEOUT(island->view(), View::Compact, 5000);
        settle();
        const QRect before = island->geometry();
        openFull();
        QCOMPARE(island->geometry(), before);
        click({ 94, 157 });   // the tallest panel
        settle();
        QCOMPARE(island->geometry(), before);
        QVERIFY(island->rect().contains(island->capsuleRect().toAlignedRect()));
    }

    // The glow must not vanish on frames where the spring makes the capsule a bit thinner.
    void glowAtAnySize()
    {
        for (double height = 3; height < 60; height += 0.3) {
            QImage image(300, 160, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            QPainter p(&image);
            SoftOutline(20).paint(p, QRectF(50, 50, 200, height), qMin(height / 2, 30.0), Qt::red, 1);
            p.end();
            QVERIFY2(qAlpha(image.pixel(150, 46)) > 0, qPrintable(QString::number(height)));
        }
    }

    // The promise of a light program: nothing moves, so nothing runs.
    void noFramesWhenPausedOrHidden()
    {
        island->setState(playing());
        QVERIFY(island->isAnimating());
        IslandState paused = playing();
        paused.isPlaying = false;
        island->setState(paused);
        QTRY_VERIFY_WITH_TIMEOUT(!island->isAnimating(), 7000);

        island->setState(playing());
        QVERIFY(island->isAnimating());
        place->setHidden(true);
        QTRY_VERIFY(!island->isAnimating());
    }

    void dragMovesAndIsRemembered()
    {
        const int before = capsuleCenterX();
        const int top = capsuleTop();
        QSignalSpy play(island.get(), &Island::playPauseRequested);
        drag({ 120, 200 });
        QVERIFY(qAbs(capsuleCenterX() - (before + 120)) <= 1);
        QCOMPARE(capsuleTop(), top + 200);
        QVERIFY(play.isEmpty());

        const int x = capsuleCenterX();
        island.reset();   // "restart"
        place = std::make_unique<TopBarController>();
        island = std::make_unique<Island>(*place);
        island->show();
        settle();
        QVERIFY(qAbs(capsuleCenterX() - x) <= 1);
        QCOMPARE(capsuleTop(), top + 200);
    }

    void staysOnScreenAndSnapsToTop()
    {
        drag({ 5000, 10 });
        const QRect area = QGuiApplication::primaryScreen()->availableGeometry();
        QVERIFY(island->x() + island->capsuleRect().right() <= area.right() + 2);
        QCOMPARE(capsuleTop(), area.y() + 10);
        mouse(QEvent::MouseMove, { -5, 20 });   // after a drag the cursor has to leave first
        openFull();   // the wide view shifts left to fit
        QVERIFY(island->x() + island->capsuleRect().right() <= area.right() + 2);
    }

    void hidesWhenThrownUp()
    {
        drag({ 0, -40 });
        QVERIFY(place->isHidden());
        QCOMPARE(island->view(), View::Line);
        // It must not open right after being put away: the cursor is still there.
        mouse(QEvent::MouseMove, { 60, 3 });
        QTest::qWait(400);
        QCOMPARE(island->view(), View::Line);
        // Leave and come back: a look at the player, then a line again.
        mouse(QEvent::MouseMove, { -60, 3 });
        mouse(QEvent::MouseMove, { 60, 3 });
        QTRY_COMPARE(island->view(), View::Full);
        mouse(QEvent::MouseMove, { -8, 3 });
        QTRY_COMPARE(island->view(), View::Line);
        settle();
        // Dragging the line down brings the island back.
        drag({ 0, 100 });
        QVERIFY(!place->isHidden());
        QCOMPARE(island->view(), View::Compact);
    }

    void loginPrompt()
    {
        QSignalSpy login(island.get(), &Island::loginRequested);
        island->setLoginPrompt("Click to log in");
        settle();
        mouse(QEvent::MouseMove, { 100, 20 });
        settle();
        QCOMPARE(island->view(), View::Compact);
        click({ 100, 20 });
        QCOMPARE(login.size(), 1);
        place->setHidden(true);   // a login request must stay visible
        QCOMPARE(island->view(), View::Compact);
    }
};

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestIsland test;
    return QTest::qExec(&test, argc, argv);
}
#include "test_island.moc"
