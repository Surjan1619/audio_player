#pragma once

#include <QColor>
#include <QList>
#include <QPixmap>
#include <QPointF>
#include <QSizeF>

class QPainter;

// Small building blocks for the island's animations. Everything is advanced by step(dt), where dt
// is the time since the last frame in seconds, so the speed does not depend on the frame rate.

// A size on a spring: it speeds up, slightly overshoots and settles. If the target changes on the
// way, the movement continues from the current speed instead of starting over.
class SpringSize
{
public:
    explicit SpringSize(QSizeF size) : m_size(size), m_target(size) {}

    QSizeF size() const { return m_size; }
    QSizeF target() const { return m_target; }
    void setTarget(QSizeF target) { m_target = target; }
    void jumpTo(QSizeF size);
    bool isMoving() const { return m_moving || m_size != m_target; }
    void step(double dt);

private:
    QSizeF m_size, m_target;
    QSizeF m_speed{ 0, 0 };
    bool m_moving = false;
};

// Glowing dots that fly apart, slow down and fade out.
class Sparks
{
public:
    void burst(QPointF pos, QPointF direction, const QColor &color, double speed);
    void burstAround(const QRectF &capsule, int count, const QColor &color);
    bool isEmpty() const { return m_dots.isEmpty(); }
    void step(double dt);
    void paint(QPainter &p) const;

private:
    struct Dot { QPointF pos, speed; double age, life, size; QColor color; };
    QList<Dot> m_dots;
};

// A blurred outline around a rounded rectangle (a shadow or a glow). The blur is computed once
// for a small square and then stretched along the sides, so painting it is cheap.
class SoftOutline
{
public:
    explicit SoftOutline(int blur) : m_blur(blur) {}
    void paint(QPainter &p, const QRectF &rect, double radius, const QColor &color, double opacity);

private:
    int m_blur;
    QPixmap m_patch;
    int m_radius = -1;
    QRgb m_color = 0;
    double m_scale = 0;
};

// A tiny blurred and darkened copy of the cover: stretched over the mini player it becomes a soft
// coloured background.
QPixmap blurredBackdrop(const QImage &cover);
