// SPDX-License-Identifier: MIT
//
// Integration tests: the real Main.qml in an offscreen window, driven with
// synthetic touches. They check the gestures that unit tests cannot see:
// which touches change the page and which pull the quick panel down.
#include "frostprovider.h"
#include "iconprovider.h"
#include "photostore.h"
#include "slideshow.h"

#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QPointingDevice>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>

#include <cstdio>

class TestApp : public QObject
{
    Q_OBJECT

private:
    QQmlApplicationEngine *m_engine = nullptr;
    QQuickWindow *m_window = nullptr;
    QPointingDevice *m_touch = nullptr;
    QTemporaryDir m_run; // stands in for /run/espresso-charged

    // Replaces the charge manager's state file, with a rename like the daemon.
    void publish(const QByteArray &text)
    {
        QFile tmp(m_run.path() + "/state.tmp");
        QVERIFY(tmp.open(QIODevice::WriteOnly));
        tmp.write(text);
        tmp.close();
        QVERIFY(::rename(QFile::encodeName(m_run.path() + "/state.tmp"),
                         QFile::encodeName(m_run.path() + "/state")) == 0);
    }
    // Adds a flat photo to the library and shows it, as espresso-photos does.
    void showPhoto(const QColor &color)
    {
        QImage image(1024, 600, QImage::Format_RGB32);
        image.fill(color);
        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "png");
        const QString library = m_run.filePath("photos");
        const auto photo = PhotoStore(library).add(buffer.data(), "flat.png");
        QVERIFY(photo);
        Slideshow show;
        show.show(photo->id, QDateTime::currentDateTimeUtc());
        QVERIFY(show.save(library));
    }
    QObject *notice() const { return m_window->findChild<QObject *>(QStringLiteral("notice")); }
    bool noticeShown() const { return notice()->property("shown").toBool(); }

    QObject *pager() const { return m_window->findChild<QObject *>(QStringLiteral("pager")); }
    QObject *panel() const { return m_window->findChild<QObject *>(QStringLiteral("panel")); }
    int page() const { return pager()->property("currentIndex").toInt(); }
    qreal panelProgress() const { return panel()->property("progress").toReal(); }

    QObject *powerDialog() const { return m_window->findChild<QObject *>(QStringLiteral("powerDialog")); }
    QString dialogMode() const { return powerDialog()->property("mode").toString(); }

    // Walks the visual tree: a Repeater's delegates are not QObject children,
    // so findChild() misses them.
    static QQuickItem *findItem(QQuickItem *root, const QString &name)
    {
        if (root->objectName() == name)
            return root;
        for (QQuickItem *child : root->childItems())
            if (QQuickItem *found = findItem(child, name))
                return found;
        return nullptr;
    }

    // Taps the middle of the item named `name`, once it is visible.
    void tapItem(const QString &name)
    {
        QQuickItem *item = findItem(m_window->contentItem(), name);
        QVERIFY2(item, qPrintable(name));
        QTRY_VERIFY2(item->isVisible(), qPrintable(name));
        const QPoint center = item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
        swipe(center, center, 1);
    }

    // Opens the quick panel and checks that logind is there (the power
    // buttons are disabled without it).
    void openPanelForPower()
    {
        panel()->setProperty("progress", 1.0);
        auto *off = m_window->findChild<QQuickItem *>(QStringLiteral("powerOff"));
        QVERIFY(off);
        if (!off->isEnabled())
            QSKIP("no logind on this machine: the power buttons are disabled");
    }

    // A finger moving from `from` to `to` in `steps` moves, ~60 Hz.
    void swipe(QPoint from, QPoint to, int steps = 12)
    {
        QTest::touchEvent(m_window, m_touch).press(0, from, m_window);
        for (int i = 1; i <= steps; ++i) {
            QTest::qWait(16);
            QTest::touchEvent(m_window, m_touch).move(0, from + (to - from) * i / steps, m_window);
        }
        QTest::touchEvent(m_window, m_touch).release(0, to, m_window);
    }

private slots:
    void init()
    {
        publish("state=charging_fast\ndischarge_notice=0\n");
        qputenv("ESPRESSO_CHARGED_STATE", (m_run.path() + "/state").toLocal8Bit());
        qputenv("ESPRESSO_PHOTOS", QFile::encodeName(m_run.filePath("photos")));
        qputenv("ESPRESSO_DRY_POWER", "1"); // Power only logs what it would do
        m_touch = QTest::createTouchDevice();
        m_engine = new QQmlApplicationEngine;
        m_engine->addImageProvider(QStringLiteral("icon"), new IconProvider);
        m_engine->addImageProvider(QStringLiteral("frost"), new FrostProvider);
        m_engine->loadFromModule("EspressoClock", "Main");
        QVERIFY(!m_engine->rootObjects().isEmpty());
        m_window = qobject_cast<QQuickWindow *>(m_engine->rootObjects().constFirst());
        QVERIFY(m_window);
        QVERIFY(QTest::qWaitForWindowExposed(m_window));
        QCOMPARE(page(), 0);
    }

    void cleanup()
    {
        delete m_engine;
        m_engine = nullptr;
        m_window = nullptr;
    }

    void horizontalSwipeChangesPage()
    {
        swipe({760, 300}, {260, 300});
        QTRY_COMPARE(page(), 1);
    }

    void slightlyDiagonalSwipeStillChangesPage()
    {
        // About 15° off the x axis: a normal, imperfect finger.
        swipe({760, 260}, {260, 395});
        QTRY_COMPARE(page(), 1);
    }

    void steepSwipeDoesNotChangePage()
    {
        // About 50° off the x axis: not meant as a page swipe.
        swipe({700, 150}, {440, 460});
        QTest::qWait(500);
        QCOMPARE(page(), 0);
    }

    void pullFromTheTopOpensThePanelNotAPage()
    {
        // Pulling down and quite sideways from the status bar.
        swipe({600, 20}, {380, 420});
        QTRY_COMPARE(panelProgress(), 1.0);
        QCOMPARE(page(), 0);
    }

    void tapOnTheTopOpensThePanel()
    {
        swipe({512, 12}, {512, 12}, 1);
        QTRY_COMPARE(panelProgress(), 1.0);
    }

    void shortPullSnapsBackClosed()
    {
        swipe({512, 20}, {512, 90}, 6); // 70 px < 25 % of the pull distance
        QTRY_COMPARE(panelProgress(), 0.0);
    }

    // An open panel closes with a swipe up anywhere: over empty space, over
    // a card and over a button (user, 2026-12-25: only the handle worked).
    void swipeUpClosesThePanel_data()
    {
        QTest::addColumn<QPoint>("from");
        QTest::newRow("empty space") << QPoint(512, 540);
        QTest::newRow("battery pill") << QPoint(390, 242);
        QTest::newRow("toggle grid") << QPoint(260, 385);
        QTest::newRow("energy card") << QPoint(640, 340);
    }
    void swipeUpClosesThePanel()
    {
        QFETCH(QPoint, from);
        swipe({512, 12}, {512, 12}, 1);
        QTRY_COMPARE(panelProgress(), 1.0);
        swipe(from, from - QPoint(0, 300));
        QTRY_COMPARE(panelProgress(), 0.0);
    }
    void mouseSwipeUpClosesThePanel_data() { swipeUpClosesThePanel_data(); }
    void mouseSwipeUpClosesThePanel()
    {
        QFETCH(QPoint, from);
        swipe({512, 12}, {512, 12}, 1);
        QTRY_COMPARE(panelProgress(), 1.0);
        QTest::mousePress(m_window, Qt::LeftButton, {}, from);
        for (int i = 1; i <= 12; ++i) {
            QTest::qWait(16);
            QTest::mouseMove(m_window, from - QPoint(0, 25 * i));
        }
        QTest::mouseRelease(m_window, Qt::LeftButton, {}, from - QPoint(0, 300));
        QTRY_COMPARE(panelProgress(), 0.0);
    }

    // With the tablet upside down the whole UI turns 180°: the panel must
    // still open with a pull down and close with a swipe up, as the user
    // sees them (user, 2026-12-25: on the tablet only the handle closed it).
    void upsideDownPanelFollowsTheUser()
    {
        QQuickItem *screen = findItem(m_window->contentItem(), QStringLiteral("screen"));
        QVERIFY(screen);
        screen->setRotation(180);
        QTRY_COMPARE(screen->rotation(), 180.0);
        const auto flip = [](QPoint p) { return QPoint(1024 - p.x(), 600 - p.y()); };
        swipe(flip({512, 20}), flip({512, 420}));
        QTRY_COMPARE(panelProgress(), 1.0);
        swipe(flip({512, 540}), flip({512, 240}));
        QTRY_COMPARE(panelProgress(), 0.0);
    }

    // The discharge notice comes from the charge manager's counter. Its
    // button sits over the panel's pull strip: a tap there must close the
    // notice, not open the panel.
    void dischargeNoticeShowsAndCloses()
    {
        QVERIFY(!noticeShown());
        publish("state=unplugged\ndischarge_notice=1\n");
        QTRY_VERIFY(noticeShown());
        auto *button = m_window->findChild<QQuickItem *>(QStringLiteral("noticeDismiss"));
        QVERIFY(button);
        QTRY_VERIFY(button->isVisible());
        const QPoint center = button->mapToScene(QPointF(button->width() / 2, button->height() / 2)).toPoint();
        QVERIFY(center.y() < 56); // really over the pull strip
        swipe(center, center, 1);
        QTRY_VERIFY(!noticeShown());
        QTest::qWait(400);
        QCOMPARE(panelProgress(), 0.0);
    }

    void dischargeNoticeGoesWhenChargingAgain()
    {
        publish("state=unplugged\ndischarge_notice=1\n");
        QTRY_VERIFY(noticeShown());
        publish("state=charging_fast\ndischarge_notice=1\n");
        QTRY_VERIFY(!noticeShown());
    }

    // Power never acts on one tap: each button opens its dialog, and only the
    // dialog's action button does anything.
    void powerOffAsksFirst()
    {
        openPanelForPower();
        tapItem(QStringLiteral("powerOff"));
        QTRY_COMPARE(dialogMode(), QStringLiteral("apagar"));
        QTest::ignoreMessage(QtInfoMsg, "Power: PowerOff (dry run)");
        tapItem(QStringLiteral("dialogConfirm"));
        QTRY_COMPARE(dialogMode(), QString());
    }

    void tapOutsideCancels()
    {
        openPanelForPower();
        tapItem(QStringLiteral("powerReboot"));
        QTRY_COMPARE(dialogMode(), QStringLiteral("reiniciar"));
        swipe({40, 560}, {40, 560}, 1); // far from the dialog's content
        QTRY_COMPARE(dialogMode(), QString());
        QCOMPARE(panelProgress(), 1.0); // the panel stays open
    }

    void swipeUpClosesAfterACanceledDialog()
    {
        openPanelForPower();
        tapItem(QStringLiteral("powerReboot"));
        QTRY_COMPARE(dialogMode(), QStringLiteral("reiniciar"));
        swipe({40, 560}, {40, 560}, 1);
        QTRY_COMPARE(dialogMode(), QString());
        QTRY_VERIFY(!powerDialog()->property("visible").toBool());
        swipe({512, 540}, {512, 240});
        QTRY_COMPARE(panelProgress(), 0.0);
    }

    void advancedLeadsToItsOwnDialog()
    {
        openPanelForPower();
        tapItem(QStringLiteral("powerAdvanced"));
        QTRY_COMPARE(dialogMode(), QStringLiteral("avanzado"));
        tapItem(QStringLiteral("advanced_download"));
        QTRY_COMPARE(dialogMode(), QStringLiteral("download"));
        QTest::ignoreMessage(QtInfoMsg, "Power: SetRebootParameter download, then Reboot (dry run)");
        tapItem(QStringLiteral("dialogConfirm"));
        QTRY_COMPARE(dialogMode(), QString());
    }

    void closingThePanelClosesTheDialog()
    {
        openPanelForPower();
        tapItem(QStringLiteral("powerAdvanced"));
        QTRY_COMPARE(dialogMode(), QStringLiteral("avanzado"));
        QMetaObject::invokeMethod(panel(), "close");
        QTRY_COMPARE(dialogMode(), QString());
    }

    void aNewPhotoDissolvesIn()
    {
        // An empty spot of the clock page, between the date and the edge.
        const auto pixel = [this] { return m_window->grabWindow().pixelColor(40, 300); };
        pager()->setProperty("currentIndex", 0);
        auto *photo = m_window->findChild<QQuickItem *>(QStringLiteral("photo"));
        QVERIFY(photo);
        photo->setProperty("duration", 2000); // slow machines (qemu) must see the middle too
        showPhoto(QColor(200, 20, 20));
        QTRY_VERIFY(pixel().red() > 130 && pixel().green() < 60);

        showPhoto(QColor(20, 20, 200));
        // On the way both photos show, and never the background alone.
        bool mixed = false;
        QColor now = pixel();
        QElapsedTimer timer;
        timer.start();
        while (!(now.blue() > 130 && now.red() < 60) && timer.elapsed() < 20000) {
            QVERIFY(now.red() + now.blue() > 150);
            mixed = mixed || (now.red() > 60 && now.blue() > 70);
            QTest::qWait(10);
            now = pixel();
        }
        QVERIFY(mixed);
        QVERIFY(now.blue() > 130 && now.red() < 60);

        // Only one picture stays in memory.
        QTRY_COMPARE(photo->property("back").value<QQuickItem *>()->property("source").toUrl(), QUrl());
        QCOMPARE(photo->property("shown").value<QQuickItem *>()->property("source").toUrl(),
                 photo->property("source").toUrl());
    }
};

QTEST_MAIN(TestApp)
#include "tst_app.moc"
