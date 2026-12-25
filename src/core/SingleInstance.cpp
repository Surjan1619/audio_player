#include "SingleInstance.h"

#include <QDebug>
#include <QLocalSocket>

#include <unistd.h>   // getuid

namespace {
constexpr int kConnectTimeoutMs = 500;
}

SingleInstance::SingleInstance(QObject *parent)
    : QObject(parent)
{
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *socket = m_server.nextPendingConnection()) {
            // Read the command once it arrives, then close the connection.
            connect(socket, &QLocalSocket::readyRead, socket, [this, socket] {
                const QByteArray command = socket->readAll().trimmed();
                if (!command.isEmpty())
                    emit commandReceived(command);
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
    return QStringLiteral("surplay-%1-%2").arg(getuid()).arg(display);
}

bool SingleInstance::send(const QByteArray &command)
{
    QLocalSocket socket;
    socket.connectToServer(serverName());
    if (!socket.waitForConnected(kConnectTimeoutMs))
        return false;
    socket.write(command + '\n');
    socket.waitForBytesWritten(kConnectTimeoutMs);
    socket.disconnectFromServer();
    return true;
}

bool SingleInstance::claim(const QByteArray &command)
{
    // 1) Is someone already listening? Then give it the command.
    if (send(command))
        return false;

    const QString name = serverName();
    // 2) Nobody is listening. The socket file may be left over from a program that crashed; remove it,
    //    otherwise listen() cannot create a new one.
    QLocalServer::removeServer(name);
    m_server.setSocketOptions(QLocalServer::UserAccessOption);   // only our own user may connect
    if (!m_server.listen(name))
        qWarning() << "Could not open the single-instance socket:" << m_server.errorString();
    return true;   // even if listen failed, keep running, just without second-copy protection
}
