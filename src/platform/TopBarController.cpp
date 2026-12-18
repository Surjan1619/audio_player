#include "TopBarController.h"

#include <QGuiApplication>
#include <QRegion>
#include <QScreen>
#include <QSettings>
#include <QWindow>

namespace {
constexpr auto kEnabledKey = "topbar/enabled";
constexpr int kTopGap = 6;   // отступ от системной панели GNOME, px
}

TopBarController::TopBarController(QObject *parent)
    : QObject(parent)
    , m_enabled(QSettings().value(kEnabledKey, true).toBool())
{
}

void TopBarController::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    QSettings().setValue(kEnabledKey, enabled);
    emit enabledChanged();
}

bool TopBarController::canPlaceWindows() const
{
    return QGuiApplication::platformName() == QLatin1String("xcb");
}

bool TopBarController::shouldUseXWayland()
{
    // Вы сами выбрали платформу (например, QT_QPA_PLATFORM=wayland) — не спорим.
    if (qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        return false;
    if (qgetenv("XDG_SESSION_TYPE") != "wayland" || qEnvironmentVariableIsEmpty("DISPLAY"))
        return false;   // не Wayland или XWayland недоступен
    if (!qgetenv("XDG_CURRENT_DESKTOP").contains("GNOME"))
        return false;   // KDE/Sway и др. — там позже будет layer-shell (см. TODO, этап 7)
    // Панель выключена — XWayland не нужен, работаем на родном Wayland.
    // QApplication ещё не создан, поэтому имя файла настроек указываем явно.
    return QSettings(QStringLiteral("audio_player"), QStringLiteral("audio_player"))
        .value(kEnabledKey, true)
        .toBool();
}

void TopBarController::attach(QWindow *window)
{
    if (!window || m_window == window)
        return;
    m_window = window;
    place();
    // Сменился экран окна или его размеры (подключили монитор, поменяли масштаб) — переставляем.
    connect(window, &QWindow::screenChanged, this, [this](QScreen *screen) {
        place();
        if (screen)
            connect(screen, &QScreen::availableGeometryChanged, this, &TopBarController::place,
                    Qt::UniqueConnection);
    });
    if (QScreen *screen = window->screen())
        connect(screen, &QScreen::availableGeometryChanged, this, &TopBarController::place,
                Qt::UniqueConnection);
    connect(window, &QWindow::widthChanged, this, &TopBarController::place);
    connect(window, &QWindow::visibleChanged, this, &TopBarController::place);
}

void TopBarController::place()
{
    if (!m_window || !m_window->screen())
        return;
    // availableGeometry — экран без системных панелей; её верх — сразу под панелью GNOME.
    const QRect area = m_window->screen()->availableGeometry();
    m_window->setPosition(area.x() + (area.width() - m_window->width()) / 2, area.y() + kTopGap);
}

void TopBarController::setMask(const QRect &rect)
{
    if (!m_window)
        return;
    m_window->setMask(rect.isEmpty() ? QRegion() : QRegion(rect));
}
