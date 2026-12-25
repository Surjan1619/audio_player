#pragma once

#include <QLocalServer>
#include <QObject>

// "Only one copy of the program".
//
// How it works: the first copy opens a local socket (a file in /run/user/<uid>/…) with a
// well-known name and listens on it. On startup a second copy tries to connect to that
// socket: if it succeeds, the program is already running. The second copy then sends it
// "show the island" and exits right away. So launching the app again from the app menu just
// raises the window that is already open instead of starting a second Spotify in the background.
//
// The socket name includes the display number, so a test copy on a virtual screen (Xvfb :99)
// does not interfere with the real one.
class SingleInstance : public QObject
{
    Q_OBJECT

public:
    explicit SingleInstance(QObject *parent = nullptr);

    // true: we are the first copy (now listening). false: a copy is already running; it has been
    // given the command, and this copy should exit.
    bool claim(const QByteArray &command = "show");
    // Only passes the command on. false: nobody is running.
    static bool send(const QByteArray &command);

signals:
    void commandReceived(const QByteArray &command);   // from another copy

private:
    static QString serverName();

    QLocalServer m_server;
};
