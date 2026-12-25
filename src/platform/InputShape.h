#pragma once

#include <QRect>

class QWindow;

// Makes only `rect` (window coordinates) react to the mouse; everything outside it is still
// painted but clicks fall through to the windows below. Needed because the island's window has
// a wide transparent margin for the glow. X11/XWayland only; elsewhere it does nothing.
// (QWindow::setMask cannot do this: it cuts off the painting as well.)
void setInputShape(QWindow *window, const QRect &rect);
