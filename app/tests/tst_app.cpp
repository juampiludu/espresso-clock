// SPDX-License-Identifier: MIT
//
// Integration tests: the real Main.qml in an offscreen window, driven with
// synthetic touches. They check the gestures that unit tests cannot see:
// which touches change the page and which pull the quick panel down.
#include "agendaevent.h"
#include "imageproviders.h"
#include "photoservice.h"
#include "photostore.h"
#include "slideshow.h"

#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QHostAddress>
#include <QPointingDevice>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTest>

#include <cstdio>
#include <memory>

class TestApp : public QObject
{
    Q_OBJECT

private:
    QQmlApplicationEngine *m_engine = nullptr;
    QQuickWindow *m_window = nullptr;
    QPointingDevice *m_touch = nullptr;
    QTemporaryDir m_run; // stands in for /run/espresso-charged
    std::unique_ptr<PhotoService> m_photos; // espresso-photos, in this process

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
    // Fills the library before the service starts, and opens "Fondos y fotos".
    QStringList openPhotos(int count, const QString &card = {})
    {
        const QString library = m_run.filePath("photos");
        QStringList ids;
        for (int i = 0; i < count; ++i) {
            QImage image(1024, 600, QImage::Format_RGB32);
            image.fill(QColor::fromHsv(i * 60, 200, 200));
            QBuffer buffer;
            buffer.open(QIODevice::WriteOnly);
            image.save(&buffer, "png");
            ids.append(PhotoStore(library).add(buffer.data(), "flat.png")->id);
        }
        // Without a current photo the service would draw one at random.
        if (!ids.isEmpty()) {
            Slideshow show;
            show.show(ids.constFirst(), QDateTime::currentDateTimeUtc());
            show.save(library);
        }
        const quint16 port = m_photos->port();
        m_photos = std::make_unique<PhotoService>(library, card);
        if (!m_photos->listen(QHostAddress::LocalHost, port))
            return {};
        QMetaObject::invokeMethod(m_window, "openApp", Q_ARG(QVariant, "fotos"), Q_ARG(QVariant, ""));
        return ids;
    }
    QString appId() const { return m_window->property("appId").toString(); }
    bool shows(const QString &name) const
    {
        const QQuickItem *item = findItem(m_window->contentItem(), name);
        return item && item->isVisible();
    }
    Slideshow slideshow() const { return Slideshow::load(m_run.filePath("photos")); }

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

    // Taps the middle of the item named `name`, once it is visible and still.
    void tapItem(const QString &name)
    {
        tapItem(findItem(m_window->contentItem(), name), name);
    }
    void tapItem(QQuickItem *item, const QString &name)
    {
        QVERIFY2(item, qPrintable(name));
        QTRY_VERIFY2(item->isVisible(), qPrintable(name));
        // Where it ends up: a new list is laid out, or a page slides in.
        const auto center = [item] {
            return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
        };
        QPoint last = center();
        for (int still = 0; still < 2; last = center()) {
            QTest::qWait(20);
            still = center() == last ? still + 1 : 0;
        }
        swipe(last, last, 1);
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

    void startApp()
    {
        m_engine = new QQmlApplicationEngine;
        addImageProviders(*m_engine);
        m_engine->loadFromModule("EspressoClock", "Main");
        QVERIFY(!m_engine->rootObjects().isEmpty());
        m_window = qobject_cast<QQuickWindow *>(m_engine->rootObjects().constFirst());
        QVERIFY(m_window);
        QVERIFY(QTest::qWaitForWindowExposed(m_window));
    }
    // Destroys the singletons too, as when the app closes.
    void stopApp()
    {
        delete m_engine;
        m_engine = nullptr;
        m_window = nullptr;
    }
    // A panel light in m_run, for the tests that turn the screen off.
    QString fakeBacklight()
    {
        const QString device = m_run.filePath("sys/class/backlight/panel");
        QDir().mkpath(device);
        for (const char *name : {"max_brightness", "brightness"}) {
            QFile file(device + '/' + name);
            if (file.open(QIODevice::WriteOnly))
                file.write("7");
        }
        return device;
    }
    void startAppWithLight()
    {
        const QByteArray before = qgetenv("ESPRESSO_SYSFS_ROOT");
        qputenv("ESPRESSO_SYSFS_ROOT", QFile::encodeName(m_run.filePath("sys")));
        startApp();
        qputenv("ESPRESSO_SYSFS_ROOT", before);
    }
    QObject *agenda() const { return m_engine->singletonInstance<QObject *>("EspressoClock.System", "Agenda"); }
    // events.json, as espresso-photos leaves it.
    void writeEvents(const QByteArray &events)
    {
        QSaveFile file(AgendaFile::path(m_run.filePath("photos")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"version": 1, "events": [)" + events + "]}");
        QVERIFY(file.commit());
    }
    void startAppAt(const char *time)
    {
        stopApp();
        qputenv("ESPRESSO_FIXED_TIME", time);
        startApp();
        qunsetenv("ESPRESSO_FIXED_TIME");
    }
    // The clock of these tests stands still: this is the next minute.
    void passTo(const char *time)
    {
        agenda()->setProperty("now", QDateTime::fromString(QLatin1String(time), Qt::ISODate));
    }
    QQuickItem *reminder() const { return findItem(m_window->contentItem(), QStringLiteral("reminder")); }
    bool reminderShown() const { return reminder()->property("shown").toBool(); }
    QString textOf(const QString &name) const
    {
        return findItem(m_window->contentItem(), name)->property("text").toString();
    }
    int rowsOfTheDay() const
    {
        return findItem(m_window->contentItem(), QStringLiteral("dayList"))->property("count").toInt();
    }
    QObject *theme() const { return m_engine->singletonInstance<QObject *>("EspressoClock.Ui", "Theme"); }

private slots:
    void init()
    {
        publish("state=charging_fast\ndischarge_notice=0\n");
        qputenv("ESPRESSO_CHARGED_STATE", (m_run.path() + "/state").toLocal8Bit());
        const QString library = m_run.filePath("photos");
        QDir(library).removeRecursively();
        m_photos = std::make_unique<PhotoService>(library);
        QVERIFY(m_photos->listen(QHostAddress::LocalHost, 0));
        qputenv("ESPRESSO_PHOTOS", QFile::encodeName(library));
        qputenv("ESPRESSO_PHOTOS_URL", "http://127.0.0.1:" + QByteArray::number(m_photos->port()));
        qputenv("ESPRESSO_DRY_POWER", "1"); // Power only logs what it would do
        QFile::remove(m_run.filePath("preferences.json"));
        qputenv("ESPRESSO_PREFERENCES", QFile::encodeName(m_run.filePath("preferences.json")));
        QFile::remove(m_run.filePath("agenda.json"));
        qputenv("ESPRESSO_AGENDA_STATE", QFile::encodeName(m_run.filePath("agenda.json")));
        m_touch = QTest::createTouchDevice();
        startApp();
        QCOMPARE(page(), 0);
    }

    void cleanup()
    {
        stopApp();
        m_photos.reset();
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
        tapItem(QStringLiteral("option_download"));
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

    void photosAreChosenFromTheGrid()
    {
        const QStringList ids = openPhotos(3);
        QCOMPARE(ids.size(), 3);
        QTRY_VERIFY(shows("photo_" + ids[1]));
        QCOMPARE(slideshow().current, ids[0]);

        tapItem("photo_" + ids[1]);
        QTRY_VERIFY(shows("detailShow"));
        QTRY_VERIFY(m_window->property("immersive").toBool());
        tapItem("detailRotating");
        QTRY_COMPARE(slideshow().off, QStringList{ids[1]});
        tapItem("detailShow");
        QTRY_COMPARE(slideshow().current, ids[1]);
        QTRY_VERIFY(!shows("detailShow"));

        tapItem("every_5");
        QTRY_COMPARE(slideshow().every, 5);
        tapItem("shuffle");
        QTRY_COMPARE(slideshow().shuffle, false);

        tapItem("photosBack");
        QTRY_COMPARE(appId(), QString());
    }

    void deletingAPhotoAsksFirst()
    {
        const QStringList ids = openPhotos(2);
        QTRY_VERIFY(shows("photo_" + ids[0]));
        const auto stored = [&] { return PhotoStore(m_run.filePath("photos")).photo(ids[0]).has_value(); };

        tapItem("photo_" + ids[0]);
        QTRY_VERIFY(shows("detailDelete"));
        QTest::qWait(400); // the whole dissolve: the button is where it looks
        tapItem("detailDelete");
        QTRY_VERIFY(shows("deleteConfirm"));
        tapItem("deleteCancel");
        QTRY_VERIFY(!shows("deleteConfirm"));
        QVERIFY(stored());

        tapItem("detailDelete");
        tapItem("deleteConfirm");
        QTRY_VERIFY(!stored());
        // First that the grid is back: while it is hidden, nothing is in it.
        QTRY_VERIFY(shows("photo_" + ids[1]));
        QTRY_VERIFY(!shows("photo_" + ids[0]));
    }

    void withoutPhotosItOffersToAddThem()
    {
        openPhotos(0);
        QTRY_VERIFY(shows("noPhotos"));
        QVERIFY(!shows("photosAdd"));
        openPhotos(1);
        QTRY_VERIFY(shows("photosAdd"));
        tapItem("photosAdd");
        QTRY_VERIFY(shows("addPhotos"));
        tapItem("photosBack"); // to the grid, not out of the app
        QTRY_VERIFY(!shows("addPhotos"));
        QCOMPARE(appId(), QStringLiteral("fotos"));
    }

    void thePhotosComeBackFromTheCard()
    {
        // A card with the copy of another library.
        QTemporaryDir card;
        QStringList ids;
        for (const QColor &color : {QColor(200, 20, 20), QColor(20, 20, 200)}) {
            QImage image(1024, 600, QImage::Format_RGB32);
            image.fill(color);
            QBuffer buffer;
            buffer.open(QIODevice::WriteOnly);
            image.save(&buffer, "png");
            ids.append(PhotoStore(card.path()).add(buffer.data(), "flat.png")->id);
        }
        openPhotos(0, card.path());
        QTRY_VERIFY(shows("recover"));
        QVERIFY(!shows("noPhotos"));
        tapItem("recoverAction");
        QTRY_VERIFY(shows("photo_" + ids[0]) && shows("photo_" + ids[1]));
        QVERIFY(!shows("recover"));
        const auto text = [this] {
            const QQuickItem *item = findItem(m_window->contentItem(), "cardText");
            return item ? item->property("text").toString() : QString();
        };
        QTRY_COMPARE(text(), QStringLiteral("Copia de seguridad al día"));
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

    // Preferences (4.7): what the user chose is still there after a restart.
    void nightModeSurvivesARestart()
    {
        QCOMPARE(theme()->property("nightAmount").toReal(), 0.0);
        panel()->setProperty("progress", 1.0);
        tapItem("nightToggle");
        QTRY_COMPARE(theme()->property("nightAmount").toReal(), 1.0);

        stopApp();
        startApp();
        // Dark from the first frame, not fading in from the day colors.
        QCOMPARE(theme()->property("nightAmount").toReal(), 1.0);
    }

    void aFixedPaletteSurvivesARestart()
    {
        QObject *preferences = m_engine->singletonInstance<QObject *>("EspressoClock.System", "Preferences");
        QVERIFY(preferences);
        const QColor automatic = theme()->property("accent").value<QColor>();
        preferences->setProperty("palette", "rosa");
        const QColor rosa("#FEA6C4");
        QTRY_COMPARE(theme()->property("accent").value<QColor>(), rosa);
        QVERIFY(automatic != rosa);

        stopApp();
        startApp();
        QCOMPARE(theme()->property("accent").value<QColor>(), rosa);
    }

    void aLockedUpsideDownScreenStaysThatWay()
    {
        stopApp();
        QFile file(m_run.filePath("preferences.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"autoRotate": false, "lockedUpsideDown": true})");
        file.close();
        startApp();
        const auto *screen = m_window->findChild<QQuickItem *>(QStringLiteral("screen"));
        QVERIFY(screen);
        QTRY_COMPARE(screen->rotation(), 180.0);
    }

    // The quick panel's round buttons (4.7)
    void theNextPhotoFromThePanel()
    {
        panel()->setProperty("progress", 1.0);
        const QQuickItem *button = findItem(m_window->contentItem(), "nextPhoto");
        QVERIFY(button);
        QTRY_COMPARE(button->property("subtitle").toString(), "Sin fotos");
        QVERIFY(!button->isEnabled());

        const QStringList ids = openPhotos(2);
        m_window->setProperty("appId", QString());
        QTRY_COMPARE(panelProgress(), 0.0);
        panel()->setProperty("progress", 1.0);
        QTRY_VERIFY(button->isEnabled());
        // Clock.now is the start of the minute: up to 59 s behind.
        const QObject *photos = m_engine->singletonInstance<QObject *>("EspressoClock.System", "Photos");
        const QDateTime next = photos->property("next").toDateTime();
        const auto label = [&](int secondsBefore) {
            QVariant text;
            QMetaObject::invokeMethod(panel(), "nextPhotoIn", Q_RETURN_ARG(QVariant, text),
                                      Q_ARG(QVariant, next.addSecs(-secondsBefore)));
            return text.toString();
        };
        QCOMPARE(label(30 * 60 + 59), "En 30 min");
        QCOMPARE(label(30 * 60), "En 30 min");
        QCOMPARE(label(20), "En 1 min");
        QVERIFY(button->property("subtitle").toString().startsWith("En "));
        tapItem("nextPhoto");
        QTRY_COMPARE(slideshow().current, ids[1]);
    }

    void photosOpenFromThePanel()
    {
        openPhotos(3);
        for (int i = 0; i < 5; ++i) {
            m_window->setProperty("appId", QString());
            QMetaObject::invokeMethod(panel(), "open"); // replaces a closing animation
            QTRY_COMPARE(panelProgress(), 1.0);
            tapItem("photosPill");
            QTRY_COMPARE(appId(), "fotos");
            QTRY_COMPARE(panelProgress(), 0.0);
            QTRY_VERIFY(shows("photosBack"));
        }
    }

    // Ajustes (4.7): the tab, the panel and the list lead to the sections.
    void settingsSections()
    {
        const auto open = [this](const char *section) {
            const QQuickItem *entry = findItem(m_window->contentItem(), QStringLiteral("section_") + section);
            return appId() == "ajustes" && entry && entry->property("chosen").toBool();
        };
        pager()->setProperty("currentIndex", 3);
        tapItem("tabBattery");
        QTRY_VERIFY(open("bateria"));
        for (const char *section : {"wifi", "pantalla", "colores", "hora", "clima", "acerca"}) {
            tapItem(QStringLiteral("section_") + section);
            QTRY_VERIFY2(open(section), section);
        }
        // From the panel to another section, with Ajustes already open.
        panel()->setProperty("progress", 1.0);
        tapItem("wifiPill");
        QTRY_VERIFY(open("wifi"));
        QTRY_COMPARE(panelProgress(), 0.0);
        tapItem("settingsBack");
        QTRY_COMPARE(appId(), QString());
        QCOMPARE(page(), 3);
    }

    void theTabLeadsToThePhotos()
    {
        openPhotos(1);
        m_window->setProperty("appId", QString());
        pager()->setProperty("currentIndex", 3);
        QTest::qWait(500);
        tapItem("tabAdd");
        QTRY_VERIFY(shows("addPhotos"));
        tapItem("photosBack"); // to the tab, where it was opened
        QTRY_COMPARE(appId(), QString());
        QCOMPARE(page(), 3);
        QTest::qWait(400); // the dissolve: the tab is back
        tapItem("tabPhotos");
        QTRY_VERIFY(shows("photosAdd"));
        QVERIFY(!shows("addPhotos"));
    }

    void colorsAreChosenInSettings()
    {
        QMetaObject::invokeMethod(m_window, "openApp", Q_ARG(QVariant, "ajustes"), Q_ARG(QVariant, "colores"));
        QTRY_VERIFY(shows("palette_rosa"));
        const QColor automatic = theme()->property("accent").value<QColor>();
        tapItem("palette_rosa");
        QTRY_COMPARE(theme()->property("accent").value<QColor>(), QColor("#FEA6C4"));
        tapItem("palette_");
        QTRY_COMPARE(theme()->property("accent").value<QColor>(), automatic);
        // Fondos y fotos comes back to where it was opened from.
        tapItem("settingPhotos");
        QTRY_COMPARE(appId(), "fotos");
        tapItem("photosBack");
        QTRY_COMPARE(appId(), "ajustes");
        QTRY_VERIFY(shows("palette_rosa"));
        tapItem("settingsBack");
        QTRY_COMPARE(appId(), QString());
    }

    void the12HourFormat()
    {
        stopApp();
        qputenv("ESPRESSO_FIXED_TIME", "2026-12-31T21:07");
        startApp();
        qunsetenv("ESPRESSO_FIXED_TIME");
        const QObject *clock = m_engine->singletonInstance<QObject *>("EspressoClock.System", "Clock");
        QCOMPARE(clock->property("time").toString(), "21:07");
        QMetaObject::invokeMethod(m_window, "openApp", Q_ARG(QVariant, "ajustes"), Q_ARG(QVariant, "hora"));
        QTRY_VERIFY(shows("settingHour24"));
        const auto example = [this] {
            return findItem(m_window->contentItem(), "settingHour24")->property("subtitle").toString()
                .replace(QChar(0xA0), u' ');
        };
        QCOMPARE(example(), "Ejemplo: 21:45");
        tapItem("settingHour24");
        QTRY_COMPARE(clock->property("time").toString(), "9:07");
        QCOMPARE(example(), "Ejemplo: 9:45 p. m.");
        const QObject *weather = m_engine->singletonInstance<QObject *>("EspressoClock.System", "Weather");
        QCOMPARE(weather->property("hour24").toBool(), false);
    }

    // The power button, as on a phone (user, 2026-12-31).
    void thePowerButton()
    {
        QObject *button = m_engine->singletonInstance<QObject *>("EspressoClock.System", "PowerButton");
        QVERIFY(button);
        QMetaObject::invokeMethod(button, "longPressed");
        QTRY_COMPARE(dialogMode(), "menu");
        QCOMPARE(panelProgress(), 0.0); // over the clock, not over the panel
        tapItem("option_avanzado");
        QTRY_COMPARE(dialogMode(), "avanzado");
        swipe({40, 560}, {40, 560}, 1);
        QTRY_COMPARE(dialogMode(), QString());

        QMetaObject::invokeMethod(button, "longPressed");
        tapItem("option_apagar");
        QTRY_COMPARE(dialogMode(), "apagar"); // it still asks
        QTest::ignoreMessage(QtInfoMsg, "Power: PowerOff (dry run)");
        tapItem("dialogConfirm");
        QTRY_COMPARE(dialogMode(), QString());
    }

    // ---- The agenda

    void todaysEventsLeadToTheCalendar()
    {
        startAppAt("2027-01-04T14:00");
        QVERIFY(!shows("todayChips"));
        writeEvents(R"(
            {"id": "a", "kind": "event", "title": "Dentista", "date": "2027-01-04", "time": "15:30", "repeat": "never", "notify": -1},
            {"id": "b", "kind": "reminder", "title": "Basura", "date": "2027-01-04", "time": "21:00", "repeat": "weekly", "notify": -1},
            {"id": "c", "kind": "birthday", "title": "Ana", "date": "1990-01-04", "repeat": "yearly", "notify": -1})");
        QTRY_VERIFY(shows("todayChips"));
        const QQuickItem *chips = findItem(m_window->contentItem(), "todayChips");
        QCOMPARE(chips->property("more").toInt(), 1);
        tapItem("todayChips");
        QTRY_COMPARE(page(), 2);
        QCOMPARE(textOf("chosenDay"), "Lunes 4 de enero");
        QCOMPARE(rowsOfTheDay(), 3);

        tapItem("day_2027-1-11"); // the reminder, a week later
        QTRY_COMPARE(textOf("chosenDay"), "Lunes 11 de enero");
        QCOMPARE(rowsOfTheDay(), 1);
        tapItem("day_2027-1-12");
        QTRY_COMPARE(rowsOfTheDay(), 0);
        // A day of the next month goes there: Carnival, by the law.
        tapItem("day_2027-2-7");
        QTRY_COMPARE(textOf("chosenDay"), "Domingo 7 de febrero");
        tapItem("day_2027-2-8");
        QTRY_COMPARE(textOf("chosenDay"), "Lunes 8 de febrero");
        QCOMPARE(rowsOfTheDay(), 2); // and the reminder
        tapItem("calendarToday");
        QTRY_COMPARE(textOf("chosenDay"), "Lunes 4 de enero");
        QVERIFY(shows("day_2027-1-4"));

        // The reminder is done with a tap, and not any more with another.
        const auto left = [this] { return agenda()->property("today").toList().size(); };
        tapItem("row_b");
        QTRY_COMPARE(left(), 2);
        tapItem("row_b");
        QTRY_COMPARE(left(), 3);
        tapItem("row_a"); // an event: nothing
        QTest::qWait(100);
        QCOMPARE(left(), 3);

        // + shows how to add one, and back returns here.
        tapItem("calendarAdd");
        QTRY_VERIFY(shows("addPhotos"));
        QCOMPARE(findItem(m_window->contentItem(), "addPhotos")->property("path").toString(), "/#2027-01-04");
        tapItem("photosBack");
        QTRY_COMPARE(appId(), QString());
        QCOMPARE(page(), 2);

        // More than what fits: it scrolls, and a mark says so.
        QVERIFY(!shows("dayScroll"));
        QByteArrayList many;
        for (int i = 0; i < 8; ++i)
            many.append(R"({"id": "m%", "kind": "event", "title": "x", "date": "2027-01-04", "repeat": "never", "notify": -1})");
        for (int i = 0; i < many.size(); ++i)
            many[i].replace('%', QByteArray::number(i));
        writeEvents(many.join(','));
        QTRY_COMPARE(rowsOfTheDay(), 8);
        QTRY_VERIFY(shows("dayScroll"));
        QQuickItem *list = findItem(m_window->contentItem(), "dayList");
        const QPoint middle = list->mapToScene(QPointF(list->width() / 2, list->height() / 2)).toPoint();
        swipe(middle + QPoint(0, 50), middle - QPoint(0, 60));
        QTRY_VERIFY(list->property("contentY").toReal() > 20);
        QCOMPARE(page(), 2);
    }

    void aReminderIsAnswered()
    {
        writeEvents(R"({"id": "b", "kind": "reminder", "title": "Basura", "date": "2027-01-04", "time": "21:00", "repeat": "daily", "notify": 0})");
        startAppAt("2027-01-04T20:59");
        QVERIFY(!reminderShown());
        passTo("2027-01-04T21:00");
        QVERIFY(reminderShown());
        QCOMPARE(reminder()->property("title").toString(), "Basura");

        // One at a time: the battery first. And none over the panel.
        publish("state=unplugged\ndischarge_notice=1\n");
        QTRY_VERIFY(noticeShown());
        QVERIFY(!reminderShown());
        publish("state=charging_fast\ndischarge_notice=0\n");
        QTRY_VERIFY(reminderShown());
        panel()->setProperty("progress", 1.0);
        QVERIFY(!reminderShown());
        panel()->setProperty("progress", 0.0);

        tapItem(findItem(reminder(), "noticeSecond"), "En 10 min");
        QTRY_VERIFY(!reminderShown());
        passTo("2027-01-04T21:09");
        QVERIFY(!reminderShown());
        passTo("2027-01-04T21:10");
        QVERIFY(reminderShown());
        QVERIFY(shows("todayChips"));
        tapItem(findItem(reminder(), "noticeDismiss"), "Listo");
        QTRY_VERIFY(!reminderShown());
        QVERIFY(!shows("todayChips")); // done
        passTo("2027-01-04T21:30");
        QVERIFY(!reminderShown());
        QCOMPARE(panelProgress(), 0.0); // the taps did not go through
    }

    void aReminderTurnsTheScreenOn()
    {
        writeEvents(R"({"id": "b", "kind": "reminder", "title": "Basura", "date": "2027-01-04", "time": "21:00", "repeat": "daily", "notify": 0})");
        stopApp();
        fakeBacklight();
        qputenv("ESPRESSO_FIXED_TIME", "2027-01-04T20:59");
        startAppWithLight();
        qunsetenv("ESPRESSO_FIXED_TIME");
        QObject *light = m_engine->singletonInstance<QObject *>("EspressoClock.System", "Backlight");
        QObject *offAgain = m_window->findChild<QObject *>("offAgain");
        QVERIFY(offAgain);
        offAgain->setProperty("interval", 300);

        // Nobody comes: off again, and it is still there later.
        light->setProperty("on", false);
        passTo("2027-01-04T21:00");
        QVERIFY(light->property("on").toBool());
        QTRY_VERIFY(!light->property("on").toBool());
        QVERIFY(reminderShown());

        // Somebody touches it: it stays on.
        offAgain->setProperty("interval", 60000);
        QMetaObject::invokeMethod(agenda(), "finish");
        passTo("2027-01-05T21:00");
        QVERIFY(light->property("on").toBool());
        QVERIFY(offAgain->property("running").toBool());
        swipe({40, 300}, {40, 300}, 1);
        QTRY_VERIFY(!offAgain->property("running").toBool());
        QVERIFY(light->property("on").toBool());

        // It was on already: nothing turns it off.
        QMetaObject::invokeMethod(agenda(), "finish");
        passTo("2027-01-06T21:00");
        QVERIFY(reminderShown());
        QVERIFY(!offAgain->property("running").toBool());
    }

    void aTouchOnlyWakesTheScreen()
    {
        stopApp();
        const QString device = fakeBacklight();
        const auto brightness = [&] {
            QFile file(device + "/brightness");
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        startAppWithLight();

        panel()->setProperty("progress", 1.0);
        tapItem("screenOff");
        QTRY_COMPARE(brightness(), "0");
        QTRY_COMPARE(panelProgress(), 0.0);

        swipe({760, 300}, {260, 300}); // it would change the page
        QCOMPARE(brightness(), "7");
        QTest::qWait(500);
        QCOMPARE(page(), 0);
        swipe({760, 300}, {260, 300}); // and now it does
        QTRY_COMPARE(page(), 1);

        // The power button: off and on; a long press turns it on and asks.
        QObject *button = m_engine->singletonInstance<QObject *>("EspressoClock.System", "PowerButton");
        panel()->setProperty("progress", 1.0);
        QMetaObject::invokeMethod(button, "shortPressed");
        QCOMPARE(brightness(), "0");
        QTRY_COMPARE(panelProgress(), 0.0);
        QMetaObject::invokeMethod(button, "shortPressed");
        QCOMPARE(brightness(), "7");
        QMetaObject::invokeMethod(button, "shortPressed");
        QMetaObject::invokeMethod(button, "longPressed");
        QCOMPARE(brightness(), "7");
        QCOMPARE(dialogMode(), "menu");
        QMetaObject::invokeMethod(button, "shortPressed"); // off: the menu goes
        QCOMPARE(brightness(), "0");
        QCOMPARE(dialogMode(), QString());
    }
};

QTEST_MAIN(TestApp)
#include "tst_app.moc"
