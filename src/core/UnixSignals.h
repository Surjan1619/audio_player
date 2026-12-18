#pragma once

#include <QObject>

class QSocketNotifier;

// Graceful shutdown on Ctrl+C (SIGINT) and SIGTERM.
//
// By default Ctrl+C kills the program instantly: destructors do not run, and the Spotify
// we started in the background is left hanging. Here the signal is turned into an ordinary
// Qt signal, quitRequested(), after which the program exits normally.
//
// The catch: almost nothing is allowed inside a Unix signal handler (no Qt, no memory
// allocation). Only write() to a file descriptor is safe. So the handler writes one byte
// into a "pipe" (socketpair), and a QSocketNotifier in the normal Qt event loop
// notices that byte and emits quitRequested(). This is the classic "self-pipe" trick.
class UnixSignals : public QObject
{
    Q_OBJECT

public:
    explicit UnixSignals(QObject *parent = nullptr);
    ~UnixSignals() override;

signals:
    void quitRequested(int signalNumber);

private:
    static void handler(int signalNumber);
    static int s_fds[2];

    QSocketNotifier *m_notifier = nullptr;
};
