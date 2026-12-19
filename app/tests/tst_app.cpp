// SPDX-License-Identifier: MIT
//
// Integration tests: the real Main.qml in an offscreen window, driven with
// synthetic touches. They check the gestures that unit tests cannot see:
// which touches change the page and which pull the quick panel down.
#include "frostprovider.h"
#include "iconprovider.h"

#include <QPointingDevice>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

class TestApp : public QObject
{
    Q_OBJECT

private:
    QQmlApplicationEngine *m_engine = nullptr;
    QQuickWindow *m_window = nullptr;
    QPointingDevice *m_touch = nullptr;

    QObject *pager() const { return m_window->findChild<QObject *>(QStringLiteral("pager")); }
    QObject *panel() const { return m_window->findChild<QObject *>(QStringLiteral("panel")); }
    int page() const { return pager()->property("currentIndex").toInt(); }
    qreal panelProgress() const { return panel()->property("progress").toReal(); }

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
};

QTEST_MAIN(TestApp)
#include "tst_app.moc"
