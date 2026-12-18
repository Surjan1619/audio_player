#include "SingleInstance.h"

#include <QDebug>
#include <QLocalSocket>

#include <unistd.h>   // getuid

namespace {
constexpr int kConnectTimeoutMs = 500;
const QByteArray kShowCommand = QByteArrayLiteral("show\n");
}

SingleInstance::SingleInstance(QObject *parent)
    : QObject(parent)
{
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *socket = m_server.nextPendingConnection()) {
            // Read the command once it arrives, then close the connection.
            connect(socket, &QLocalSocket::readyRead, socket, [this, socket] {
                if (socket->readAll().startsWith(kShowCommand.trimmed()))
                    emit activationRequested();
                socket->disconnectFromServer();
            });
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        }
    });
}

QString SingleInstance::serverName()
{
    // Display number: ":0" → "0", ":99" → "99"; on pure Wayland, the name of the Wayland socket.
    QString display = qEnvironmentVariable("DISPLAY");
    if (display.isEmpty())
        display = qEnvironmentVariable("WAYLAND_DISPLAY", QStringLiteral("none"));
    display.remove(QLatin1Char(':'));
    return QStringLiteral("audio_player-%1-%2").arg(getuid()).arg(display);
}

bool SingleInstance::claim()
{
    const QString name = serverName();

    // 1) Is someone already listening? Then ask it to show its window.
    QLocalSocket probe;
    probe.connectToServer(name);
    if (probe.waitForConnected(kConnectTimeoutMs)) {
        probe.write(kShowCommand);
        probe.waitForBytesWritten(kConnectTimeoutMs);
        probe.disconnectFromServer();
        return false;
    }

    // 2) Nobody is listening. The socket file may be left over from a program that crashed; remove it,
    //    otherwise listen() cannot create a new one.
    QLocalServer::removeServer(name);
    m_server.setSocketOptions(QLocalServer::UserAccessOption);   // only our own user may connect
    if (!m_server.listen(name))
        qWarning() << "Could not open the single-instance socket:" << m_server.errorString();
    return true;   // even if listen failed, keep running, just without second-copy protection
}
