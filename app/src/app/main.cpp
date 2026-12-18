// SPDX-License-Identifier: MIT
#include "signalwatcher.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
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
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("EspressoClock", "Main");

    return app.exec();
}
