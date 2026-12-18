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
        qWarning() << "UnixSignals: socketpair не создан — Ctrl+C будет завершать программу резко";
        return;
    }

    m_notifier = new QSocketNotifier(s_fds[1], QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, [this] {
        char signalNumber = 0;
        if (::read(s_fds[1], &signalNumber, 1) == 1) {
            // Следующий такой же сигнал (второй Ctrl+C) — уже по умолчанию, то есть сразу
            // убить: на случай, если штатное завершение почему-то зависнет.
            ::signal(signalNumber, SIG_DFL);
            emit quitRequested(signalNumber);
        }
    });

    struct sigaction action = {};
    action.sa_handler = &UnixSignals::handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;   // прерванные системные вызовы продолжатся сами
    ::sigaction(SIGINT, &action, nullptr);
    ::sigaction(SIGTERM, &action, nullptr);
}

UnixSignals::~UnixSignals()
{
    // Возвращаем поведение по умолчанию: если завершение зависнет, второй Ctrl+C убьёт сразу.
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
    // Здесь — только write(): это одна из немногих функций, безопасных в обработчике сигнала.
    const char byte = char(signalNumber);
    [[maybe_unused]] const auto written = ::write(s_fds[0], &byte, 1);
}
