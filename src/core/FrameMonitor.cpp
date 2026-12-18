#include "FrameMonitor.h"

#include <QDebug>
#include <QQuickWindow>

#include <atomic>
#include <chrono>
#include <memory>

namespace {
constexpr qint64 kSlowFrameMs = 50;   // a longer frame is a visible stutter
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
    qInfo() << "Stutter detector enabled: reporting hitches only";
    m_lagTimer.setTimerType(Qt::PreciseTimer);
    m_lagTimer.setInterval(kLagTickMs);
    connect(&m_lagTimer, &QTimer::timeout, this, [this] {
        const qint64 late = m_lagClock.restart() - kLagTickMs;
        if (late > kLagReportMs)
            qInfo().noquote() << QStringLiteral("[stutter] GUI thread was busy for %1 ms (main window: %2)")
                                     .arg(late).arg(mainState());
    });
    m_lagClock.start();
    m_lagTimer.start();
}

void FrameMonitor::watch(QQuickWindow *window, const QString &name)
{
    // The signals below arrive on the render thread (each window has its own), so the frame start
    // time is kept in an atomic, and printing is sent to the GUI thread (QueuedConnection).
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
    qInfo().noquote() << QStringLiteral("[stutter] %1: frame took %2 ms (main window: %3)")
                             .arg(name).arg(ms).arg(mainState());
}

QString FrameMonitor::mainState() const
{
    if (!m_main->isVisible())
        return QStringLiteral("hidden");
    switch (m_main->visibility()) {
    case QWindow::Minimized: return QStringLiteral("minimized");
    case QWindow::Hidden: return QStringLiteral("hidden");
    default: break;
    }
    return m_main->isActive() ? QStringLiteral("visible, active") : QStringLiteral("visible, inactive");
}
