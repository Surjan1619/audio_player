#include "InputShape.h"

#include <QGuiApplication>
#include <QWindow>

#include <xcb/xcb.h>
#include <xcb/xcbext.h>

void setInputShape(QWindow *window, const QRect &rect)
{
    const auto *x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    if (QGuiApplication::platformName() != QLatin1String("xcb") || !x11 || !window || !window->handle())
        return;

    // The SHAPE extension request "ShapeRectangles", written out by hand: this one request is not
    // worth a dependency on libxcb-shape. Layout: X11 Nonrectangular Window Shape Extension, 1.1.
    struct {
        uint8_t majorOpcode;      // filled in by xcb
        uint8_t minorOpcode;      // likewise
        uint16_t length;          // likewise
        uint8_t operation = 0;    // Set
        uint8_t kind = 2;         // Input
        uint8_t ordering = 0;     // UnSorted
        uint8_t pad = 0;
        uint32_t window;
        int16_t xOffset = 0, yOffset = 0;
    } request = {};
    request.kind = 2;
    request.window = uint32_t(window->winId());

    const double scale = window->devicePixelRatio();
    xcb_rectangle_t area = { int16_t(rect.x() * scale), int16_t(rect.y() * scale),
                             uint16_t(qMax(1.0, rect.width() * scale)),
                             uint16_t(qMax(1.0, rect.height() * scale)) };

    static xcb_extension_t shape = { "SHAPE", 0 };
    const xcb_protocol_request_t protocol = { 2, &shape, 1 /* ShapeRectangles */, 1 };
    iovec parts[4] = {};          // xcb uses the two entries before the ones we pass
    parts[2] = { &request, sizeof(request) };
    parts[3] = { &area, sizeof(area) };

    xcb_connection_t *connection = x11->connection();
    const xcb_query_extension_reply_t *extension = xcb_get_extension_data(connection, &shape);
    if (!extension || !extension->present)
        return;
    xcb_send_request(connection, 0, parts + 2, &protocol);
    xcb_flush(connection);
}
