#include "TopBarController.h"

#include <QGuiApplication>
#include <QSettings>

namespace {
constexpr auto kEnabledKey = "topbar/enabled";
constexpr auto kCenterXKey = "topbar/centerX";
constexpr auto kOffsetYKey = "topbar/offsetY";
constexpr auto kHiddenKey = "topbar/hidden";
constexpr int kTopGap = 6;             // gap below the GNOME system bar, px
constexpr int kMinVisibleHeight = 50;  // how much must stay above the bottom edge
constexpr int kSnapToTop = 24;         // released closer than this to the top: stick to the top edge
constexpr int kHideBeyondTop = 10;     // released this far above the top edge: hide
constexpr int kMaxAboveTop = 40;       // while dragging, it may go this far above the top edge
}

TopBarController::TopBarController(QObject *parent)
    : QObject(parent)
{
    const QSettings settings;
    m_enabled = settings.value(kEnabledKey, true).toBool();
    m_hidden = settings.value(kHiddenKey, false).toBool();
    m_centerShare = qBound(0.0, settings.value(kCenterXKey, 0.5).toDouble(), 1.0);
    m_offsetY = qMax(kTopGap, settings.value(kOffsetYKey, kTopGap).toInt());
}

void TopBarController::setHidden(bool hidden)
{
    if (m_hidden == hidden)
        return;
    m_hidden = hidden;
    QSettings().setValue(kHiddenKey, hidden);
    emit hiddenChanged();
}

void TopBarController::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    QSettings().setValue(kEnabledKey, enabled);
    emit enabledChanged();
}

int TopBarController::centerX(int width, const QRect &area) const
{
    const int wanted = m_dragging ? m_dragPos.x() : area.x() + qRound(m_centerShare * area.width());
    const int half = (width + 1) / 2;
    const int min = area.x() + half;
    return qBound(min, wanted, qMax(min, area.x() + area.width() - half));
}

int TopBarController::top(const QRect &area) const
{
    if (m_dragging)
        return m_dragPos.y();
    // Hidden: always at the top edge, wherever it was before.
    const int offset = m_hidden ? kTopGap : m_offsetY;
    return area.y() + qMin(offset, qMax(kTopGap, area.height() - kMinVisibleHeight));
}

void TopBarController::beginDrag(QPoint cursor, QPoint islandTopCenter)
{
    m_grabOffset = islandTopCenter - cursor;
    m_dragPos = islandTopCenter;
    m_dragging = true;
}

void TopBarController::dragTo(QPoint cursor, const QRect &area)
{
    if (!m_dragging)
        return;
    const QPoint wanted = cursor + m_grabOffset;
    const int minY = area.y() - kMaxAboveTop;
    m_dragPos = { qBound(area.left(), wanted.x(), area.right()),
                  qBound(minY, wanted.y(), qMax(minY, area.y() + area.height() - kMinVisibleHeight)) };
}

void TopBarController::endDrag(const QRect &area)
{
    if (!m_dragging)
        return;
    m_dragging = false;

    if (area.width() > 0)
        m_centerShare = qBound(0.0, double(m_dragPos.x() - area.x()) / area.width(), 1.0);
    const int offset = m_dragPos.y() - area.y();
    m_offsetY = offset < kTopGap + kSnapToTop ? kTopGap : offset;

    QSettings settings;
    settings.setValue(kCenterXKey, m_centerShare);
    settings.setValue(kOffsetYKey, m_offsetY);
    setHidden(offset < -kHideBeyondTop);   // thrown up past the top edge
}

bool TopBarController::canPlaceWindows()
{
    // "offscreen" is the platform the tests run on.
    const QString platform = QGuiApplication::platformName();
    return platform == QLatin1String("xcb") || platform == QLatin1String("offscreen");
}

bool TopBarController::shouldUseXWayland()
{
    // You chose the platform yourself (e.g. QT_QPA_PLATFORM=wayland): no arguing.
    if (qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        return false;
    if (qgetenv("XDG_SESSION_TYPE") != "wayland" || qEnvironmentVariableIsEmpty("DISPLAY"))
        return false;   // not Wayland, or XWayland is unavailable
    // KDE/Sway etc.: layer-shell could be used there later (see TODO.md).
    return qgetenv("XDG_CURRENT_DESKTOP").contains("GNOME");
}
