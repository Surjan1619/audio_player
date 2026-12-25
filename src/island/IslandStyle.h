#pragma once

#include <QColor>
#include <QSize>
#include <QString>

// Sizes and colours shared by Island.cpp and IslandPaint.cpp.
namespace style {
// Transparent margin around the capsule: room for the glow, the sparks and the spring's overshoot.
constexpr int kSide = 34, kTop = 28, kBottom = 36;
constexpr int kGap = 4;           // from the place given by TopBarController to the capsule

constexpr QSize kLineSize(130, 6), kPeekSize(400, 72), kFullSize(500, 196);
constexpr int kRowHeight = 34;
constexpr int kBigCover = 104;
constexpr double kPopSeconds = 0.5;

const QColor kBackground(0x0a, 0x0a, 0x0f), kText(0xf2, 0xf2, 0xf7), kDim(0xa3, 0xa3, 0xb8),
    kFaint(0x7c, 0x7c, 0x96), kAccent(0x8f, 0x72, 0xff), kAccent2(0xff, 0x6f, 0xa3),
    kError(0xff, 0x6b, 0x7a);

inline QColor withAlpha(QColor c, double a)
{
    c.setAlphaF(float(qBound(0.0, a, 1.0)));
    return c;
}
inline QColor mix(const QColor &a, const QColor &b, double t)
{
    const auto m = [t](int x, int y) { return int(x + (y - x) * t); };
    return QColor(m(a.red(), b.red()), m(a.green(), b.green()), m(a.blue(), b.blue()));
}
inline double smooth(double t)
{
    t = qBound(0.0, t, 1.0);
    return t * t * (3 - 2 * t);
}
inline QString formatTime(int ms)
{
    const int sec = qMax(0, ms / 1000);
    return QStringLiteral("%1:%2").arg(sec / 60).arg(sec % 60, 2, 10, QLatin1Char('0'));
}
}
