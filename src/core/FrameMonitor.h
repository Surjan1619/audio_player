#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

class QQuickWindow;

// Датчик рывков — для отладки плавности. Включается флагом --debug-frames или
// переменной AUDIO_PLAYER_DEBUG_FRAMES=1 и пишет в терминал только настоящие заминки:
//
//   • «долгий кадр»: от начала подготовки кадра (beforeSynchronizing) до его вывода
//     на экран (frameSwapped) прошло больше 50 мс. Меряем в потоке отрисовки, поэтому
//     видно и то, что основной поток не замечает: например, когда оконная система
//     придерживает показ кадра. Паузы, когда кадр просто не нужен (ничего не движется),
//     сюда не попадают — раньше датчик по паузам между кадрами путал их с рывками;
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

    void reportSlowFrame(const QString &name, qint64 ms);

    QQuickWindow *m_main;
    QTimer m_lagTimer;
    QElapsedTimer m_lagClock;
};
