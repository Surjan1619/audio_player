#include "FrameMonitor.h"

#include <QDebug>
#include <QQuickWindow>

namespace {
constexpr qint64 kSmoothGapMs = 30;   // кадры чаще — значит, идёт анимация
constexpr qint64 kHitchMs = 50;       // пауза длиннее посреди анимации — рывок
constexpr qint64 kIdleMs = 300;       // пауза ещё длиннее — скорее перерыв между анимациями
constexpr int kLagTickMs = 10;
constexpr qint64 kLagReportMs = 80;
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
    m_windows.insert(window, { name, {}, 1000, 0 });
    m_windows[window].sinceLastFrame.start();
    // afterAnimating приходит в основном потоке на каждом кадре окна.
    connect(window, &QQuickWindow::afterAnimating, this, [this, window] {
        WindowStats &s = m_windows[window];
        const qint64 gap = s.sinceLastFrame.restart();
        if (s.pendingHitch > 0 && gap <= kSmoothGapMs)   // после паузы кадры снова частые
            qInfo().noquote() << QStringLiteral("[рывки] %1: запинка %2 мс посреди анимации (главное окно: %3)")
                                     .arg(s.name).arg(s.pendingHitch).arg(mainState());
        s.pendingHitch = (s.lastGap <= kSmoothGapMs && gap > kHitchMs && gap < kIdleMs) ? gap : 0;
        s.lastGap = gap;
    });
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
