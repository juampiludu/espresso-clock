// SPDX-License-Identifier: MIT
#include <QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    // Owns the event loop and the connection to the platform plugin (eglfs).
    QGuiApplication app(argc, argv);

    // Parses (or loads the precompiled) QML and creates the object tree.
    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Spike", "Main");

    // Sleeps until there is something to do: touch, timer, repaint request.
    return app.exec();
}
