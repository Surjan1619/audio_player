#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

class QQuickWindow;

// Stutter detector, for debugging smoothness. Enabled with the --debug-frames flag or
// AUDIO_PLAYER_DEBUG_FRAMES=1 and prints only real hitches to the terminal:
//
//   • "slow frame": more than 50 ms passed from the start of frame preparation
//     (beforeSynchronizing) to its presentation (frameSwapped). Measured on the render thread, so
//     it also catches what the GUI thread does not notice, e.g. when the window system
//     holds back a frame. Pauses when no frame is needed (nothing moves) are not counted:
//     the earlier version, based on gaps between frames, confused them with stutters;
//   • "GUI thread busy": a 10 ms timer fired more than 80 ms late, which means
//     something held the event loop (heavy work, waiting for the GPU).
//
// Every report includes whether the main window is visible, so the cases can be compared.
class FrameMonitor : public QObject
{
    Q_OBJECT

public:
    explicit FrameMonitor(QQuickWindow *mainWindow, QObject *parent = nullptr);
    void watch(QQuickWindow *window, const QString &name);

private:
    QString mainState() const;

    void reportSlowFrame(const QString &name, qint64 ms);

    QQuickWindow *m_main;
    QTimer m_lagTimer;
    QElapsedTimer m_lagClock;
};
