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
            // Читаем команду, когда она дойдёт, и закрываем соединение.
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
    // Номер дисплея: ":0" → "0", ":99" → "99"; на чистом Wayland — имя wayland-сокета.
    QString display = qEnvironmentVariable("DISPLAY");
    if (display.isEmpty())
        display = qEnvironmentVariable("WAYLAND_DISPLAY", QStringLiteral("none"));
    display.remove(QLatin1Char(':'));
    return QStringLiteral("audio_player-%1-%2").arg(getuid()).arg(display);
}

bool SingleInstance::claim()
{
    const QString name = serverName();

    // 1) Уже кто-то слушает? Тогда просим его показать окно.
    QLocalSocket probe;
    probe.connectToServer(name);
    if (probe.waitForConnected(kConnectTimeoutMs)) {
        probe.write(kShowCommand);
        probe.waitForBytesWritten(kConnectTimeoutMs);
        probe.disconnectFromServer();
        return false;
    }

    // 2) Никого нет. Файл сокета мог остаться от программы, которая упала, — убираем его,
    //    иначе listen() не сможет создать новый.
    QLocalServer::removeServer(name);
    m_server.setSocketOptions(QLocalServer::UserAccessOption);   // подключаться может только наш пользователь
    if (!m_server.listen(name))
        qWarning() << "Не удалось открыть сокет одной копии:" << m_server.errorString();
    return true;   // даже если listen не удался — работаем, просто без защиты от второй копии
}
