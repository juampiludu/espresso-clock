// SPDX-License-Identifier: MIT
#include "frostprovider.h"
#include "iconprovider.h"
#include "signalwatcher.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>
#include <csignal>

int main(int argc, char *argv[])
{
    // Connects to the platform plugin: eglfs on the tablet (full screen
    // through KMS/GBM), xcb or wayland in a window on the PC.
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("espresso-clock"));

    // systemd stops services with SIGTERM. Turn it into a normal event-loop
    // exit, so Qt tears down cleanly and the unit ends with status 0 (eglfs's
    // own handler would exit(1)). Installed after QGuiApplication so that it
    // takes precedence over the platform's handler.
    SignalWatcher stopSignals({SIGTERM, SIGINT});
    QObject::connect(&stopSignals, &SignalWatcher::received, &app, &QCoreApplication::quit);

    QQmlApplicationEngine engine;
    // The engine takes ownership of the provider.
    engine.addImageProvider(QStringLiteral("icon"), new IconProvider);
    engine.addImageProvider(QStringLiteral("frost"), new FrostProvider);

    // Development switches (also used to take screenshots on the PC):
    //   ESPRESSO_PAGE=<n>      start on page n
    //   ESPRESSO_NIGHT=1       start in night mode
    //   ESPRESSO_PANEL=1       start with the quick panel open
    //   ESPRESSO_APP=<id>      start with an app open (e.g. sistema)
    //   ESPRESSO_NOTICE=1      start with the discharge notice shown
    //   ESPRESSO_DIALOG=<mode> start with a power dialog open (apagar, reiniciar,
    //                          avanzado, app, recovery, download)
    //   ESPRESSO_SEED=#rrggbb  pretend the photo suggests this color (Wallpaper)
    engine.setInitialProperties({
        {QStringLiteral("initialPage"), qEnvironmentVariableIntValue("ESPRESSO_PAGE")},
        {QStringLiteral("startNight"), qEnvironmentVariableIntValue("ESPRESSO_NIGHT") != 0},
        {QStringLiteral("startPanel"), qEnvironmentVariableIntValue("ESPRESSO_PANEL") != 0},
        {QStringLiteral("startApp"), qEnvironmentVariable("ESPRESSO_APP")},
        {QStringLiteral("startNotice"), qEnvironmentVariableIntValue("ESPRESSO_NOTICE") != 0},
        {QStringLiteral("startDialog"), qEnvironmentVariable("ESPRESSO_DIALOG")},
    });

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("EspressoClock", "Main");

    //   ESPRESSO_SCREENSHOT=<file.png>  save one frame after 1.5 s and quit
    //   (on the PC: QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software).
    const QString screenshot = qEnvironmentVariable("ESPRESSO_SCREENSHOT");
    if (!screenshot.isEmpty() && !engine.rootObjects().isEmpty()) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QTimer::singleShot(1500, &app, [window, screenshot] {
            if (window)
                window->grabWindow().save(screenshot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
