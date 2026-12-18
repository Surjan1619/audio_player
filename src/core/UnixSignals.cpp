#include "UnixSignals.h"

#include <QDebug>
#include <QSocketNotifier>

#include <csignal>
#include <sys/socket.h>
#include <unistd.h>

int UnixSignals::s_fds[2] = { -1, -1 };

UnixSignals::UnixSignals(QObject *parent)
    : QObject(parent)
{
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, s_fds) != 0) {
        qWarning() << "UnixSignals: socketpair not created, Ctrl+C will terminate the program abruptly";
        return;
    }

    m_notifier = new QSocketNotifier(s_fds[1], QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, [this] {
        char signalNumber = 0;
        if (::read(s_fds[1], &signalNumber, 1) == 1) {
            // The next identical signal (a second Ctrl+C) uses the default action, i.e. kills
            // immediately: in case the graceful shutdown hangs for some reason.
            ::signal(signalNumber, SIG_DFL);
            emit quitRequested(signalNumber);
        }
    });

    struct sigaction action = {};
    action.sa_handler = &UnixSignals::handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;   // interrupted system calls resume automatically
    ::sigaction(SIGINT, &action, nullptr);
    ::sigaction(SIGTERM, &action, nullptr);
}

UnixSignals::~UnixSignals()
{
    // Restore the default behaviour: if shutdown hangs, a second Ctrl+C kills immediately.
    ::signal(SIGINT, SIG_DFL);
    ::signal(SIGTERM, SIG_DFL);
    for (int &fd : s_fds) {
        if (fd >= 0)
            ::close(fd);
        fd = -1;
    }
}

void UnixSignals::handler(int signalNumber)
{
    // Only write() here: it is one of the few functions that are safe in a signal handler.
    const char byte = char(signalNumber);
    [[maybe_unused]] const auto written = ::write(s_fds[0], &byte, 1);
}
