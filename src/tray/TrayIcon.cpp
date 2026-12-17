#include "TrayIcon.h"

#include <QMenu>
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
    p.setBrush(QColor("#1ed760"));          // зелёный круг
    p.drawEllipse(4, 4, 56, 56);

    p.setBrush(QColor("#121212"));          // тёмный треугольник «play»
    const QPointF play[] = { {26, 18}, {26, 46}, {48, 32} };
    p.drawPolygon(play, 3);

    return QIcon(pix);
}
