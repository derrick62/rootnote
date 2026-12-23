#include "ui/main_window.h"

#include <QApplication>
#include <QDataStream>
#include <QDir>
#include <QIcon>
#include <QLocalServer>
#include <QLockFile>
#include <QThread>
#include <QLocalSocket>
#include <QUrl>

int main(int argc, char *argv[])
{
    // Qt 6.11's native PipeWire audio backend can segfault in libpipewire-module-protocol-native
    // when a Bluetooth sink disappears. Default to the PulseAudio backend (which works over
    // pipewire-pulse as well) unless the user explicitly chose another backend.
    if (!qEnvironmentVariableIsSet("QT_AUDIO_BACKEND"))
        qputenv("QT_AUDIO_BACKEND", "pulseaudio");

    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("Rootnote"));
    QApplication::setApplicationName(QStringLiteral("Rootnote"));
    QApplication::setDesktopFileName(QStringLiteral("rootnote"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("rootnote")));

    // Accept plain paths and file:// URLs; make them absolute before forwarding.
    QStringList paths;
    for (const QString &arg : app.arguments().mid(1)) {
        const QUrl url = QUrl::fromUserInput(arg, QDir::currentPath(), QUrl::AssumeLocalFile);
        if (url.isLocalFile()) paths << url.toLocalFile();
    }

    // One window only: a second launch hands its files to the first.
    const QString serverName = QStringLiteral("rootnote-") + qEnvironmentVariable("USER", QStringLiteral("user"));
    QLockFile lock(QDir::tempPath() + QLatin1Char('/') + serverName + QStringLiteral(".lock"));
    lock.setStaleLockTime(0);
    const bool first = lock.tryLock(); // held until this process ends
    QLocalSocket socket;
    socket.connectToServer(serverName);
    bool running = socket.waitForConnected(200);
    for (int attempt = 0; !first && !running && attempt < 50; ++attempt) {
        QThread::msleep(100); // the first instance is still starting
        socket.connectToServer(serverName);
        running = socket.waitForConnected(200);
    }
    if (running) {
        QByteArray data;
        QDataStream out(&data, QIODevice::WriteOnly);
        out << paths;
        socket.write(data);
        socket.waitForBytesWritten(1000);
        socket.disconnectFromServer();
        return 0;
    }

    QLocalServer::removeServer(serverName); // left over from a crash
    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    server.listen(serverName);

    Rootnote::MainWindow window;
    QObject::connect(&server, &QLocalServer::newConnection, &window, [&server, &window] {
        QLocalSocket *client = server.nextPendingConnection();
        QObject::connect(client, &QLocalSocket::disconnected, &window, [client, &window] {
            QStringList received;
            const QByteArray data = client->readAll();
            QDataStream in(data);
            in >> received;
            if (!received.isEmpty()) window.openPaths(received);
            window.showNormal();
            window.raise();
            window.activateWindow();
            client->deleteLater();
        });
    });
    window.show();
    if (!paths.isEmpty()) window.openPaths(paths);
    return app.exec();
}
