#pragma once

#include <QObject>
#include <QPointer>
#include <QRect>
#include <QtQml/qqmlregistration.h>

#include <QWindow>   // the full type is needed: QWindow* is a parameter of a Q_INVOKABLE method

// Helper for the "island" bar at the top centre of the screen (TopBar.qml).
//
// What QML cannot do by itself but this class can:
//   • place the window exactly at the top centre, below the GNOME system bar
//     (we take the "available" screen area, without the GNOME bar, and its top edge);
//   • set the window mask: the bar window is larger than the visible capsule (room for expanding and shadow),
//     and the transparent edges must not catch clicks; the mask tells the system
//     which part of the window "exists" for the mouse;
//   • remember whether the bar is enabled (QSettings, key topbar/enabled).
//
// Wayland and GNOME: on Wayland a program cannot choose its window position, and GNOME does not
// support the panel protocol (wlr-layer-shell). So in a GNOME session main.cpp runs
// the program through XWayland (QT_QPA_PLATFORM=xcb), where positioning and "always on top" work.
class TopBarController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")

    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)
    // true: the window can be placed anywhere (X11/XWayland); on pure Wayland it cannot.
    Q_PROPERTY(bool canPlaceWindows READ canPlaceWindows CONSTANT)

public:
    explicit TopBarController(QObject *parent = nullptr);

    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool canPlaceWindows() const;

    // QML calls this once, when the bar window is created; after that we keep it
    // at the top centre ourselves (also when the screen/resolution changes).
    Q_INVOKABLE void attach(QWindow *window);
    // Mask in window coordinates. An empty rectangle removes the mask.
    Q_INVOKABLE void setMask(const QRect &rect);

    // Did the user minimize the window, or did GNOME "minimize" it because the workspace changed?
    // In X11 both look the same (Iconic state), so we compare the window's workspace
    // (_NET_WM_DESKTOP) with the current one (_NET_CURRENT_DESKTOP). Not X11: true.
    Q_INVOKABLE bool isOnCurrentWorkspace(QWindow *window) const;

    // Whether the program should run through XWayland so the bar lands in place.
    // Called in main.cpp BEFORE QApplication is created (that is where the Qt platform is chosen).
    static bool shouldUseXWayland();

signals:
    void enabledChanged();

private:
    void place();

    QPointer<QWindow> m_window;
    bool m_enabled = true;
};
