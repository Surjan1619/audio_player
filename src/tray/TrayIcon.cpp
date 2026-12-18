#include "TrayIcon.h"

#include <QAction>
#include <QMenu>
#include <QSignalBlocker>
#include <QPainter>
#include <QPixmap>

TrayIcon::TrayIcon(QObject *parent)
    : QSystemTrayIcon(parent)
    , m_menu(new QMenu)   // у QMenu нет родителя-виджета, поэтому удаляем сами в деструкторе
{
    setIcon(makeIcon());
    setToolTip("Audio Player");

    // Меню по правому клику. Пункты Prev / Play / Next добавим на этапе 7.
    m_menu->addAction("Показать / спрятать окно", this, &TrayIcon::toggleWindowRequested);
    // Пункт с галочкой: включить/выключить панель вверху экрана.
    m_topBarAction = m_menu->addAction("Панель вверху экрана");
    m_topBarAction->setCheckable(true);
    connect(m_topBarAction, &QAction::toggled, this, &TrayIcon::topBarToggled);
    m_menu->addSeparator();
    m_menu->addAction("Выйти", this, &TrayIcon::quitRequested);
    setContextMenu(m_menu);

    // Левый клик по иконке. Внимание: в GNOME через AppIndicator левый клик
    // обычно тоже открывает меню, и сигнал activated может не прийти — это нормально.
    connect(this, &QSystemTrayIcon::activated, this, &TrayIcon::onActivated);
}

TrayIcon::~TrayIcon()
{
    delete m_menu;
}

void TrayIcon::setTopBarChecked(bool checked)
{
    const QSignalBlocker blocker(m_topBarAction);   // не отправлять topBarToggled в ответ
    m_topBarAction->setChecked(checked);
}

void TrayIcon::onActivated(QSystemTrayIcon::ActivationReason reason)
{
    if (reason == QSystemTrayIcon::Trigger)
        emit toggleWindowRequested();
}

// Рисуем иконку кодом, чтобы на первом этапе не зависеть от файлов и SVG-плагина.
// Позже заменим на нормальную иконку из resources/icons/.
QIcon TrayIcon::makeIcon()
{
    QPixmap pix(64, 64);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#8f72ff"));          // фиолетовый круг — цвет акцента из Theme.qml
    p.drawEllipse(4, 4, 56, 56);

    p.setBrush(QColor("#ffffff"));          // белый треугольник «play»
    const QPointF play[] = { {26, 18}, {26, 46}, {48, 32} };
    p.drawPolygon(play, 3);

    return QIcon(pix);
}
