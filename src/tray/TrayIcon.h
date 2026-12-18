#pragma once

#include <QSystemTrayIcon>

class QAction;
class QMenu;

// Иконка в системном трее (в Ubuntu — справа в верхней панели).
// Класс только сообщает «пользователь хочет X» через сигналы;
// что именно делать, решает тот, кто к ним подключился (сейчас — main.cpp).
class TrayIcon : public QSystemTrayIcon
{
    Q_OBJECT   // нужен для сигналов/слотов; обрабатывается moc при сборке

public:
    explicit TrayIcon(QObject *parent = nullptr);
    ~TrayIcon() override;

    // Отметить галочку «Панель вверху экрана» (без отправки сигнала).
    void setTopBarChecked(bool checked);
    // Что играет: подсказка над иконкой, строка в меню и текст кнопки ⏯.
    // Пустой title — ничего не играет (кнопки управления прячутся).
    void setNowPlaying(const QString &title, const QString &artists, bool isPlaying);

signals:
    void toggleWindowRequested();   // показать/спрятать главное окно
    void quitRequested();           // выйти из программы
    void topBarToggled(bool enabled);   // включить/выключить панель-«остров» вверху экрана
    void previousRequested();
    void playPauseRequested();
    void nextRequested();

private:
    void onActivated(QSystemTrayIcon::ActivationReason reason);
    static QIcon makeIcon();

    QMenu *m_menu = nullptr;
    QAction *m_topBarAction = nullptr;
    QAction *m_nowPlayingAction = nullptr;   // строка «Трек — исполнитель» (некликабельная)
    QAction *m_previousAction = nullptr;
    QAction *m_playPauseAction = nullptr;
    QAction *m_nextAction = nullptr;
    QAction *m_controlsSeparator = nullptr;
};
