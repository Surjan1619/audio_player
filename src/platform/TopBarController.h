#pragma once

#include <QObject>
#include <QPoint>
#include <QRect>

// Where the island is on the screen. It does no drawing and does not touch the window:
// Island asks "where should I be?" and moves itself. All positions are screen coordinates.
//
//   • By default: the top centre of the available area (the screen without the GNOME bar).
//   • Moving: Island calls beginDrag() / dragTo() / endDrag() with the cursor position.
//   • The place is saved as a share of the screen width (topbar/centerX, 0..1: the centre of
//     the island) and pixels from the top (topbar/offsetY), so it survives a restart and a
//     resolution change. Released near the top edge, the island "sticks" to it.
//   • Released ABOVE the top edge (thrown upwards): it hides (topbar/hidden) into a thin line.
//     Hovering the line shows the island, dragging the line down brings it back for good.
//
// On Wayland a program cannot choose its window position, and GNOME does not support the panel
// protocol (wlr-layer-shell). So in a GNOME session main.cpp runs the program through XWayland
// (QT_QPA_PLATFORM=xcb), where positioning and "always on top" work.
class TopBarController : public QObject
{
    Q_OBJECT

public:
    explicit TopBarController(QObject *parent = nullptr);

    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool isHidden() const { return m_hidden; }
    void setHidden(bool hidden);
    bool isDragging() const { return m_dragging; }

    // Centre X of something `width` wide, so that all of it stays inside the area.
    int centerX(int width, const QRect &area) const;
    int top(const QRect &area) const;

    // islandTopCenter is where the island is now; it follows the cursor from there.
    void beginDrag(QPoint cursor, QPoint islandTopCenter);
    void dragTo(QPoint cursor, const QRect &area);
    void endDrag(const QRect &area);

    // true: the window can be placed anywhere (X11/XWayland); on pure Wayland it cannot.
    static bool canPlaceWindows();
    // Whether the program should run through XWayland so the island lands in place.
    // Called in main.cpp BEFORE QApplication is created (that is where the Qt platform is chosen).
    static bool shouldUseXWayland();

signals:
    void enabledChanged();
    void hiddenChanged();

private:
    bool m_enabled = true;
    bool m_hidden = false;
    bool m_dragging = false;
    double m_centerShare = 0.5;
    int m_offsetY = 0;
    QPoint m_grabOffset;   // from the cursor to the island's top centre while dragging
    QPoint m_dragPos;      // the island's top centre while dragging
};
