#include "FrameMonitor.h"

#include <QDebug>
#include <QQuickWindow>

#include <atomic>
#include <chrono>
#include <memory>

namespace {
constexpr qint64 kSlowFrameMs = 50;   // кадр дольше — глаз заметит подёргивание
constexpr int kLagTickMs = 10;
constexpr qint64 kLagReportMs = 80;

qint64 nowMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
}

FrameMonitor::FrameMonitor(QQuickWindow *mainWindow, QObject *parent)
    : QObject(parent)
    , m_main(mainWindow)
{
    qInfo() << "Датчик рывков включён: пишу только заминки";
    m_lagTimer.setTimerType(Qt::PreciseTimer);
    m_lagTimer.setInterval(kLagTickMs);
    connect(&m_lagTimer, &QTimer::timeout, this, [this] {
        const qint64 late = m_lagClock.restart() - kLagTickMs;
        if (late > kLagReportMs)
            qInfo().noquote() << QStringLiteral("[рывки] основной поток был занят %1 мс (главное окно: %2)")
                                     .arg(late).arg(mainState());
    });
    m_lagClock.start();
    m_lagTimer.start();
}

void FrameMonitor::watch(QQuickWindow *window, const QString &name)
{
    // Сигналы ниже приходят в потоке отрисовки (у каждого окна он свой), поэтому время
    // начала кадра храним в atomic, а печатать отправляем в основной поток (QueuedConnection).
    auto frameStart = std::make_shared<std::atomic<qint64>>(0);
    connect(window, &QQuickWindow::beforeSynchronizing, this, [frameStart] {
        frameStart->store(nowMs());
    }, Qt::DirectConnection);
    connect(window, &QQuickWindow::frameSwapped, this, [this, frameStart, name] {
        const qint64 start = frameStart->exchange(0);
        if (start == 0)
            return;
        const qint64 took = nowMs() - start;
        if (took > kSlowFrameMs)
            QMetaObject::invokeMethod(this, [this, name, took] { reportSlowFrame(name, took); },
                                      Qt::QueuedConnection);
    }, Qt::DirectConnection);
}

void FrameMonitor::reportSlowFrame(const QString &name, qint64 ms)
{
    qInfo().noquote() << QStringLiteral("[рывки] %1: кадр рисовался %2 мс (главное окно: %3)")
                             .arg(name).arg(ms).arg(mainState());
}

QString FrameMonitor::mainState() const
{
    if (!m_main->isVisible())
        return QStringLiteral("спрятано");
    switch (m_main->visibility()) {
    case QWindow::Minimized: return QStringLiteral("свёрнуто");
    case QWindow::Hidden: return QStringLiteral("спрятано");
    default: break;
    }
    return m_main->isActive() ? QStringLiteral("видно, активно") : QStringLiteral("видно, не активно");
}
