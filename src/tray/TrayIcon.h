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

signals:
    void toggleWindowRequested();   // показать/спрятать главное окно
    void quitRequested();           // выйти из программы
    void topBarToggled(bool enabled);   // включить/выключить панель-«остров» вверху экрана

private:
    void onActivated(QSystemTrayIcon::ActivationReason reason);
    static QIcon makeIcon();

    QMenu *m_menu = nullptr;
    QAction *m_topBarAction = nullptr;
};
