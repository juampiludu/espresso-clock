// SPDX-License-Identifier: MIT
//
// espresso-photos serve <library> [port]       the service (default port: 80)
//     ESPRESSO_CARD: where to keep a copy of the library (default: nowhere)
// espresso-photos import <library> <file>...   import photos, with timings
// espresso-photos list <library>               what the library holds
#include "photoservice.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QTextStream>

namespace {
// Peak resident memory so far, in MB (VmHWM); 0 when unknown.
int peakMemoryMb()
{
    QFile file(QStringLiteral("/proc/self/status"));
    if (!file.open(QIODevice::ReadOnly))
        return 0;
    const QList<QByteArray> lines = file.readAll().split('\n');
    for (const QByteArray &line : lines)
        if (line.startsWith("VmHWM:"))
            return line.mid(6).trimmed().split(' ').constFirst().toInt() / 1024;
    return 0;
}

QString describe(const PhotoStore::Photo &p)
{
    return QStringLiteral("%1  %2  scrim %3  %4")
        .arg(p.id, p.dominant.isValid() ? p.dominant.name() : QStringLiteral("grey   "))
        .arg(p.scrim, 0, 'f', 2)
        .arg(p.name);
}
} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    QTextStream out(stdout);
    QTextStream err(stderr);

    if ((args.size() == 3 || args.size() == 4) && args[1] == QLatin1String("serve")) {
        const quint16 port = args.size() == 4 ? args[3].toUShort() : 80;
        PhotoService service(args[2], qEnvironmentVariable("ESPRESSO_CARD"));
        if (port == 0 || !service.listen(QHostAddress::Any, port)) {
            err << "could not listen on port " << port << '\n';
            return 1;
        }
        out << "listening on port " << port << Qt::endl;
        return app.exec();
    }
    if (args.size() == 3 && args[1] == QLatin1String("list")) {
        const QList<PhotoStore::Photo> photos = PhotoStore(args[2]).photos();
        for (const PhotoStore::Photo &p : photos)
            out << describe(p) << '\n';
        return 0;
    }
    if (args.size() < 4 || args[1] != QLatin1String("import")) {
        err << "usage: espresso-photos serve <library> [port]\n"
               "       espresso-photos import <library> <file>...\n"
               "       espresso-photos list <library>\n";
        return 2;
    }

    PhotoStore store(args[2]);
    int failed = 0;
    for (const QString &path : args.mid(3)) {
        QFile file(path);
        QElapsedTimer timer;
        timer.start();
        QString error = QStringLiteral("could not open it");
        const auto photo = file.open(QIODevice::ReadOnly)
                               ? store.add(file.readAll(), QFileInfo(path).fileName(), {}, &error)
                               : std::nullopt;
        if (photo) {
            out << describe(*photo) << "  " << timer.elapsed() << " ms, peak " << peakMemoryMb() << " MB\n";
        } else {
            err << path << ": " << error << '\n';
            ++failed;
        }
        out.flush();
    }
    return failed ? 1 : 0;
}
