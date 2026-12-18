#pragma once

#include <QObject>

class QSocketNotifier;

// Аккуратное завершение по Ctrl+C (SIGINT) и SIGTERM.
//
// По умолчанию Ctrl+C убивает программу мгновенно: деструкторы не вызываются, и Spotify,
// который мы запустили в фоне, остаётся висеть. Здесь сигнал превращается в обычный
// Qt-сигнал quitRequested(), после которого программа выходит штатно.
//
// Тонкость: внутри обработчика Unix-сигнала почти ничего нельзя делать (нельзя трогать Qt,
// выделять память). Безопасно только write() в файловый дескриптор. Поэтому обработчик пишет
// один байт в «трубу» (socketpair), а QSocketNotifier уже в обычном цикле событий Qt
// замечает этот байт и испускает quitRequested(). Это классический приём «self-pipe».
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
