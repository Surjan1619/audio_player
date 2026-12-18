#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QTimer>

class QQuickWindow;

// Датчик рывков — для отладки плавности. Включается флагом --debug-frames или
// переменной AUDIO_PLAYER_DEBUG_FRAMES=1 и пишет в терминал только настоящие заминки:
//
//   • «рывок»: кадры шли часто, потом пауза 50–300 мс, и снова часто — то есть анимация
//     не закончилась, а запнулась (глаз видит подёргивание). Паузы длиннее — это обычно
//     промежуток между двумя анимациями, их не считаем;
//   • «основной поток занят»: таймер на 10 мс сработал с опозданием больше 80 мс —
//     значит, цикл событий что-то держало (тяжёлая работа, ожидание видеокарты).
//
// К каждой записи добавляется, видно ли главное окно, — чтобы сравнивать случаи.
class FrameMonitor : public QObject
{
    Q_OBJECT

public:
    explicit FrameMonitor(QQuickWindow *mainWindow, QObject *parent = nullptr);
    void watch(QQuickWindow *window, const QString &name);

private:
    QString mainState() const;

    struct WindowStats {
        QString name;
        QElapsedTimer sinceLastFrame;
        qint64 lastGap = 1000;
        qint64 pendingHitch = 0;   // подозрительная пауза: рывок, если следом кадры снова частые
    };
    QQuickWindow *m_main;
    QHash<QQuickWindow *, WindowStats> m_windows;
    QTimer m_lagTimer;
    QElapsedTimer m_lagClock;
};
