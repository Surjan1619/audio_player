#include "TopBarController.h"

#include <QGuiApplication>
#include <xcb/xcb.h>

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

namespace {
// Прочитать свойство-число (CARDINAL) окна X11. -1 — свойства нет.
long readCardinal(xcb_connection_t *c, xcb_window_t window, const char *name)
{
    const xcb_intern_atom_cookie_t ac = xcb_intern_atom(c, true, uint16_t(qstrlen(name)), name);
    xcb_intern_atom_reply_t *atom = xcb_intern_atom_reply(c, ac, nullptr);
    if (!atom)
        return -1;
    const xcb_atom_t id = atom->atom;
    free(atom);
    if (id == XCB_ATOM_NONE)
        return -1;
    const xcb_get_property_cookie_t pc = xcb_get_property(c, false, window, id, XCB_ATOM_CARDINAL, 0, 1);
    xcb_get_property_reply_t *reply = xcb_get_property_reply(c, pc, nullptr);
    long value = -1;
    if (reply && xcb_get_property_value_length(reply) >= 4)
        value = *static_cast<const uint32_t *>(xcb_get_property_value(reply));
    free(reply);
    return value;
}
}

bool TopBarController::isOnCurrentWorkspace(QWindow *window) const
{
    auto *x11 = qApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!window || !x11)
        return true;
    xcb_connection_t *c = x11->connection();
    const xcb_screen_t *screen = xcb_setup_roots_iterator(xcb_get_setup(c)).data;
    const long current = readCardinal(c, screen->root, "_NET_CURRENT_DESKTOP");
    const long own = readCardinal(c, xcb_window_t(window->winId()), "_NET_WM_DESKTOP");
    // 0xFFFFFFFF — окно «на всех столах»; нет данных — считаем, что на текущем.
    return current < 0 || own < 0 || own == 0xFFFFFFFFL || own == current;
}
