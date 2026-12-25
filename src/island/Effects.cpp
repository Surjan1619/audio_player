#include "Effects.h"

#include <QImage>
#include <QPainter>
#include <QRandomGenerator>

#include <cmath>

namespace {
double random(double from, double to) { return from + QRandomGenerator::global()->generateDouble() * (to - from); }
}

// ---------------- SpringSize ----------------

void SpringSize::jumpTo(QSizeF size)
{
    m_size = m_target = size;
    m_speed = { 0, 0 };
    m_moving = false;
}

void SpringSize::step(double dt)
{
    constexpr double kStiffness = 330, kDamping = 26;   // about 4 % overshoot, settles in 0.35 s
    // Small sub-steps: with a long frame the spring would otherwise become unstable.
    for (double left = dt; left > 0; left -= 0.004) {
        const double h = std::min(left, 0.004);
        const QSizeF force = (m_target - m_size) * kStiffness - m_speed * kDamping;
        m_speed += force * h;
        m_size += m_speed * h;
    }
    const QSizeF rest = m_target - m_size;
    m_moving = std::abs(rest.width()) + std::abs(rest.height()) > 0.4
               || std::abs(m_speed.width()) + std::abs(m_speed.height()) > 8;
    if (!m_moving)
        jumpTo(m_target);
    m_size = m_size.expandedTo({ 4, 3 });
}

// ---------------- Sparks ----------------

void Sparks::burst(QPointF pos, QPointF direction, const QColor &color, double speed)
{
    QColor c = color.toHsv();
    c.setHsvF(float(std::fmod(c.hsvHueF() + random(0.94, 1.06), 1.0)), c.hsvSaturationF() * float(random(0.5, 1)), 1);
    m_dots.append({ pos, direction * speed * random(0.4, 1.3), 0, random(0.6, 1.2), random(1.2, 3), c });
}

void Sparks::burstAround(const QRectF &capsule, int count, const QColor &color)
{
    for (int i = 0; i < count; ++i) {
        const double angle = random(0, 2 * M_PI);
        const QPointF dir(std::cos(angle), std::sin(angle));
        burst(capsule.center() + QPointF(dir.x() * capsule.width() / 2, dir.y() * capsule.height() / 2),
              dir, color, 55);
    }
}

void Sparks::step(double dt)
{
    for (Dot &d : m_dots) {
        d.age += dt;
        d.pos += d.speed * dt;
        d.speed *= std::exp(-1.8 * dt);
        d.speed.ry() += 14 * dt;   // a hint of gravity
    }
    m_dots.removeIf([](const Dot &d) { return d.age >= d.life; });
}

void Sparks::paint(QPainter &p) const
{
    p.setPen(Qt::NoPen);
    for (const Dot &d : m_dots) {
        const double left = 1 - d.age / d.life;
        QColor c = d.color;
        c.setAlphaF(float(0.22 * left));
        p.setBrush(c);
        p.drawEllipse(d.pos, d.size * 2.4 * left, d.size * 2.4 * left);
        c.setAlphaF(float(left));
        p.setBrush(c);
        p.drawEllipse(d.pos, d.size * left, d.size * left);
    }
}

// ---------------- SoftOutline ----------------

void SoftOutline::paint(QPainter &p, const QRectF &rect, double radius, const QColor &color, double opacity)
{
    if (opacity <= 0.01)
        return;
    // Whole pixels, otherwise thin seams appear between the pieces.
    const QRect in = rect.toRect();
    // Rounding may make the corners a pixel larger than half of the height: they still have to fit.
    const int r = qMin(qRound(radius), qMin(in.width(), in.height()) / 2);
    if (r < 1)
        return;
    const double scale = p.device()->devicePixelRatio();
    const int corner = r + m_blur;
    if (m_patch.isNull() || r != m_radius || color.rgb() != m_color || !qFuzzyCompare(scale, m_scale)) {
        m_radius = r;
        m_color = color.rgb();
        m_scale = scale;
        const int side = int(std::ceil((2 * corner + 1) * scale));
        QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < side; ++y) {
            auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < side; ++x) {
                // How far this pixel is outside the rounded corner.
                const double dx = qMax(0.0, std::abs((x + 0.5) / scale - corner - 0.5) - 0.5);
                const double dy = qMax(0.0, std::abs((y + 0.5) / scale - corner - 0.5) - 0.5);
                const double t = qBound(0.0, 1 - (std::hypot(dx, dy) - r) / m_blur, 1.0);
                const int a = int(255 * t * t * (0.35 + 0.65 * t));
                line[x] = qPremultiply(qRgba(color.red(), color.green(), color.blue(), a));
            }
        }
        m_patch = QPixmap::fromImage(image);
    }

    const QRect out = in.adjusted(-m_blur, -m_blur, m_blur, m_blur);
    const int xs[] = { out.left(), out.left() + corner, out.right() + 1 - corner, out.right() + 1 };
    const int ys[] = { out.top(), out.top() + corner, out.bottom() + 1 - corner, out.bottom() + 1 };
    const double c = corner * scale, end = m_patch.width();
    const double from[] = { 0, c, end - c, end };
    p.save();
    p.setOpacity(p.opacity() * qMin(1.0, opacity));
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col) {
            if (row == 1 && col == 1)
                continue;   // under the capsule: not visible
            const QRectF to(xs[col], ys[row], xs[col + 1] - xs[col], ys[row + 1] - ys[row]);
            if (to.isEmpty())
                continue;
            p.drawPixmap(to, m_patch, QRectF(from[col], from[row], from[col + 1] - from[col], from[row + 1] - from[row]));
        }
    p.restore();
}

// ---------------- Backdrop ----------------

QPixmap blurredBackdrop(const QImage &cover)
{
    if (cover.isNull())
        return {};
    // Down to a few pixels and back up again is a cheap and very strong blur.
    QImage small = cover.scaled(9, 9, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                       .scaled(72, 72, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                       .convertToFormat(QImage::Format_RGB32);
    for (int y = 0; y < small.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(small.scanLine(y));
        // Darker at the bottom, where the small text and the buttons are.
        const double light = 0.52 - 0.3 * y / small.height();
        for (int x = 0; x < small.width(); ++x) {
            const QColor c = QColor::fromRgb(line[x]);
            // Richer colours, but a white cover must not make the text unreadable.
            const double value = qMin(0.8, c.valueF()) * light + 0.02;
            line[x] = QColor::fromHsvF(qMax(0.f, c.hsvHueF()), qMin(1.f, c.hsvSaturationF() * 1.25f), float(value)).rgb();
        }
    }
    return QPixmap::fromImage(small);
}
