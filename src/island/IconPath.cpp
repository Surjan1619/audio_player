#include "IconPath.h"

#include <QHash>

#include <cctype>
#include <cstdlib>

QPainterPath pathFromSvg(const char *s)
{
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);   // the SVG default
    QPointF pos, start, control;   // control: the last Bézier control point, for the S command
    char command = 0;

    const auto skip = [&] { while (*s == ' ' || *s == ',') ++s; };
    const auto number = [&] {
        skip();
        // Not strtod: it depends on the locale, where the decimal separator may be a comma.
        double sign = 1, value = 0, scale = 1;
        if (*s == '-') { sign = -1; ++s; }
        while (std::isdigit(uchar(*s)))
            value = value * 10 + (*s++ - '0');
        if (*s == '.') {
            ++s;
            while (std::isdigit(uchar(*s)))
                value += (*s++ - '0') * (scale /= 10);
        }
        return sign * value;
    };

    for (skip(); *s; skip()) {
        if (std::isalpha(uchar(*s)))
            command = *s++;
        else if (!std::isdigit(uchar(*s)) && *s != '-' && *s != '.')
            break;   // not path data
        const bool relative = std::islower(uchar(command));
        const QPointF base = relative ? pos : QPointF();
        const auto point = [&] { const double x = number(); return base + QPointF(x, number()); };

        switch (std::toupper(uchar(command))) {
        case 'M':
            pos = start = point();
            path.moveTo(pos);
            command = relative ? 'l' : 'L';   // more numbers after M mean L
            break;
        case 'L': path.lineTo(pos = point()); break;
        case 'H': pos.setX(base.x() + number()); path.lineTo(pos); break;
        case 'V': pos.setY(base.y() + number()); path.lineTo(pos); break;
        case 'C':
        case 'S': {
            const bool smooth = std::toupper(uchar(command)) == 'S';
            const QPointF c1 = smooth ? 2 * pos - control : point();
            control = point();
            pos = point();
            path.cubicTo(c1, control, pos);
            continue;   // keep `control` for a following S
        }
        case 'Z': path.closeSubpath(); pos = start; break;
        default: return path;
        }
        control = pos;
    }
    return path;
}

const QPainterPath &iconPath(Icon icon)
{
    static QHash<int, QPainterPath> cache;
    const auto it = cache.constFind(int(icon));
    if (it != cache.cend())
        return *it;

    const char *data = "";
    switch (icon) {
    case Icon::Play: data = "M8 5v14l11-7z"; break;
    case Icon::Pause: data = "M6 19h4V5H6v14zm8-14v14h4V5h-4z"; break;
    case Icon::Previous: data = "M6 6h2v12H6zm3.5 6l8.5 6V6z"; break;
    case Icon::Next: data = "M6 18l8.5-6L6 6v12zM16 6v12h2V6h-2z"; break;
    case Icon::Shuffle: data = "M10.59 9.17L5.41 4 4 5.41l5.17 5.17 1.42-1.41zM14.5 4l2.04 2.04L4 18.59 5.41 20 17.96 7.46 20 9.5V4h-5.5zm.33 9.41l-1.41 1.41 3.13 3.13L14.5 20H20v-5.5l-2.04 2.04-3.13-3.13z"; break;
    case Icon::Repeat: data = "M7 7h10v3l4-4-4-4v3H5v6h2V7zm10 10H7v-3l-4 4 4 4v-3h12v-6h-2v4z"; break;
    case Icon::RepeatOne: data = "M7 7h10v3l4-4-4-4v3H5v6h2V7zm10 10H7v-3l-4 4 4 4v-3h12v-6h-2v4zm-4-2V9h-1l-2 1v1h1.5v4H13z"; break;
    case Icon::Speaker: data = "M17 2H7c-1.1 0-2 .9-2 2v16c0 1.1.9 1.99 2 1.99L17 22c1.1 0 2-.9 2-2V4c0-1.1-.9-2-2-2zm-5 2c1.1 0 2 .9 2 2s-.9 2-2 2c-1.11 0-2-.9-2-2s.89-2 2-2zm0 16c-2.76 0-5-2.24-5-5s2.24-5 5-5 5 2.24 5 5-2.24 5-5 5zm0-8c-1.66 0-3 1.34-3 3s1.34 3 3 3 3-1.34 3-3-1.34-3-3-3z"; break;
    case Icon::Volume: data = "M3 9v6h4l5 5V4L7 9H3zm13.5 3c0-1.77-1.02-3.29-2.5-4.03v8.05c1.48-.73 2.5-2.25 2.5-4.02zM14 3.23v2.06c2.89.86 5 3.54 5 6.71s-2.11 5.85-5 6.71v2.06c4.01-.91 7-4.49 7-8.77s-2.99-7.86-7-8.77z"; break;
    case Icon::Muted: data = "M3 9v6h4l5 5V4L7 9H3zM21 9.41L19.59 8 17.5 10.09 15.41 8 14 9.41l2.09 2.09L14 13.59 15.41 15l2.09-2.09L19.59 15 21 13.59l-2.09-2.09z"; break;
    case Icon::Heart: data = "M12 21.35l-1.45-1.32C5.4 15.36 2 12.28 2 8.5 2 5.42 4.42 3 7.5 3c1.74 0 3.41.81 4.5 2.09C13.09 3.81 14.76 3 16.5 3 19.58 3 22 5.42 22 8.5c0 3.78-3.4 6.86-8.55 11.54L12 21.35z"; break;
    case Icon::HeartOutline: data = "M16.5 3c-1.74 0-3.41.81-4.5 2.09C10.91 3.81 9.24 3 7.5 3 4.42 3 2 5.42 2 8.5c0 3.78 3.4 6.86 8.55 11.54L12 21.35l1.45-1.32C18.6 15.36 22 12.28 22 8.5 22 5.42 19.58 3 16.5 3zm-4.4 15.55l-.1.1-.1-.1C7.14 14.24 4 11.39 4 8.5 4 6.5 5.5 5 7.5 5c1.54 0 3.04.99 3.57 2.36h1.87C13.46 5.99 14.96 5 16.5 5c2 0 3.5 1.5 3.5 3.5 0 2.89-3.14 5.74-7.9 10.05z"; break;
    case Icon::Queue: data = "M15 6H3v2h12V6zm0 4H3v2h12v-2zM3 16h8v-2H3v2zM17 6v8.18c-.31-.11-.65-.18-1-.18-1.66 0-3 1.34-3 3s1.34 3 3 3 3-1.34 3-3V8h3V6h-5z"; break;
    case Icon::Moon: data = "M10 2c-1.82 0-3.53.5-5 1.35C7.99 5.08 10 8.3 10 12s-2.01 6.92-5 8.65C6.47 21.5 8.18 22 10 22c5.52 0 10-4.48 10-10S15.52 2 10 2z"; break;
    case Icon::Check: data = "M9 16.17L4.83 12l-1.42 1.41L9 19 21 7l-1.41-1.41z"; break;
    case Icon::Open: data = "M19 19H5V5h7V3H5c-1.11 0-2 .9-2 2v14c0 1.1.89 2 2 2h14c1.1 0 2-.9 2-2v-7h-2v7zM14 3v2h3.59l-9.83 9.83 1.41 1.41L19 6.41V10h2V3h-7z"; break;
    case Icon::Music: data = "M12 3v10.55c-.59-.34-1.27-.55-2-.55-2.21 0-4 1.79-4 4s1.79 4 4 4 4-1.79 4-4V7h4V3h-6z"; break;
    }
    return *cache.insert(int(icon), pathFromSvg(data));
}
