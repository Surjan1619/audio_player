// How the island looks. Nothing here changes the state: every frame is painted from scratch from
// the values that Island::tick() has moved.

#include "Island.h"
#include "IslandStyle.h"

#include <QPainter>
#include <QPainterPath>

#include <cmath>

using namespace style;

namespace {
// Paints something with extra transparency and puts the painter back afterwards.
class Layer
{
public:
    Layer(QPainter &p, double opacity) : m_p(p)
    {
        p.save();
        p.setOpacity(p.opacity() * qBound(0.0, opacity, 1.0));
    }
    ~Layer() { m_p.restore(); }
    Q_DISABLE_COPY_MOVE(Layer)

private:
    QPainter &m_p;
};

void scaleAround(QPainter &p, QPointF center, double scale)
{
    p.translate(center);
    p.scale(scale, scale);
    p.translate(-center);
}

// 0 → 1 → 0, for "pops".
double hump(double t) { return t <= 0 || t >= 1 ? 0 : std::sin(t * M_PI); }
}

void Island::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setPen(Qt::NoPen);
    const QRectF c = capsuleRect();
    const double radius = qMin(qMin(c.width(), c.height()) / 2, 30.0);
    // How much of a line it is: 1 when tucked away.
    const double line = m_viewAlpha[int(View::Line)];
    const double body = 1 - line;

    // A track change makes the capsule "twitch".
    const double twitch = 1 + 0.05 * hump(m_flash / 0.45) * body;

    // A dark shadow, and a glow in the cover colour that breathes with the music. They get the
    // enlarged rectangle instead of a scaled painter: their pieces must stay on whole pixels.
    const double breath = m_calm ? 1 : 1 + 0.42 * std::sin(m_spin * 2 * M_PI / 3.2);
    const double flash = m_flash < 1.4 ? 0.7 * smooth(m_flash / 0.15) * smooth((1.4 - m_flash) / 1.1) : 0;
    QRectF outer(QPointF(), c.size() * twitch);
    outer.moveCenter(c.center());
    m_shadow.paint(p, outer.translated(0, 5), radius, Qt::black, 0.6 * body);
    m_glow.paint(p, outer, radius, m_mood, (0.42 * m_play * breath + flash) * body);

    p.save();
    scaleAround(p, c.center(), twitch);
    p.setBrush(mix(kBackground, mix(QColor(0xd8, 0xd8, 0xe0), m_mood, 0.35), line));
    p.drawRoundedRect(c, radius, radius);
    if (line > 0)
        paintLine(p, c);

    // The mini player's background: the blurred cover, slowly drifting.
    const double full = m_viewAlpha[int(View::Full)];
    const auto backdrop = [&](const QPixmap &pixmap, double opacity) {
        if (pixmap.isNull() || opacity <= 0)
            return;
        Layer layer(p, opacity);
        const double zoom = 1.25 * c.width() / pixmap.width();
        QTransform t;
        t.translate(c.x() - c.width() * 0.125 * (1 + 0.9 * std::sin(m_spin * 0.35)), c.y());
        t.scale(zoom, c.height() / pixmap.height());
        QBrush brush(pixmap);
        brush.setTransform(t);
        p.setBrush(brush);
        p.drawRoundedRect(c, radius, radius);
    };
    backdrop(m_oldBackdrop, full * (1 - smooth(m_coverFade)));
    backdrop(m_backdrop, full * smooth(m_coverFade));

    // While the size changes, the content must not stick out of the capsule.
    p.save();
    if (m_size.isMoving())
        p.setClipRect(c.adjusted(1, 1, -1, -1));
    if (full > 0) {
        Layer layer(p, full);
        paintVisualizer(p, c);
        paintFull(p, c.translated(0, (1 - full) * -10));   // slides in from above
    }
    if (const double a = m_viewAlpha[int(View::Compact)]; a > 0) {
        Layer layer(p, a);
        paintCompact(p, c);
    }
    if (const double a = m_viewAlpha[int(View::Peek)]; a > 0) {
        Layer layer(p, a);
        paintPeek(p, c.translated((1 - a) * -14, 0));
    }
    p.restore();

    if (body > 0) {
        Layer layer(p, body);
        paintRing(p, c, radius);
    }

    // A band of light runs across. Painted as the capsule's own fill, so it needs no clipping.
    if (m_shine < 0.9 && body > 0) {
        const double x = c.left() - 80 + (c.width() + 160) * smooth(m_shine / 0.9);
        QLinearGradient light(x - 45, c.top(), x + 45, c.top() + 32);
        light.setColorAt(0, QColor(255, 255, 255, 0));
        light.setColorAt(0.5, QColor(255, 255, 255, 62));
        light.setColorAt(1, QColor(255, 255, 255, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(light);
        p.drawRoundedRect(c, radius, radius);
    }
    p.restore();

    m_sparks.paint(p);
}

void Island::paintLine(QPainter &p, const QRectF &r)
{
    // The tucked-away line is a tiny progress bar. It is repainted only when Spotify answers.
    if (m_state.durationMs <= 0)
        return;
    Layer layer(p, m_viewAlpha[int(View::Line)]);
    p.setPen(Qt::NoPen);
    p.setBrush(m_mood);
    const double w = qMax(r.height(), r.width() * progressMs() / m_state.durationMs);
    p.drawRoundedRect(QRectF(r.topLeft(), QSizeF(w, r.height())), r.height() / 2, r.height() / 2);
}

void Island::paintRing(QPainter &p, const QRectF &r, double radius)
{
    // Two coloured lights run around the edge.
    const QRectF edge = r.adjusted(0.9, 0.9, -0.9, -0.9);
    const double round = qMax(0.0, radius - 0.9);
    QConicalGradient lights(r.center(), -m_spin * 360 / 5.2);
    const QColor dark(255, 255, 255, 24);
    lights.setColorAt(0, m_mood);
    lights.setColorAt(0.28, dark);
    lights.setColorAt(0.5, kAccent2);
    lights.setColorAt(0.78, dark);
    lights.setColorAt(1, m_mood);
    p.setBrush(Qt::NoBrush);
    {
        Layer layer(p, 0.35 + 0.6 * m_play);
        p.setPen(QPen(QBrush(lights), 1.8));
        p.drawRoundedRect(edge, round, round);
    }

    // In the small views the edge also shows the progress: a line from the top centre, clockwise.
    const double small = m_viewAlpha[int(View::Compact)] + m_viewAlpha[int(View::Peek)];
    if (small <= 0.01 || m_state.durationMs <= 0 || !m_loginPrompt.isEmpty())
        return;
    const double share = double(progressMs()) / m_state.durationMs;
    if (share <= 0.002)
        return;
    QPainterPath path;
    path.moveTo(edge.center().x(), edge.top());
    path.lineTo(edge.right() - round, edge.top());
    path.arcTo(edge.right() - 2 * round, edge.top(), 2 * round, 2 * round, 90, -90);
    path.lineTo(edge.right(), edge.bottom() - round);
    path.arcTo(edge.right() - 2 * round, edge.bottom() - 2 * round, 2 * round, 2 * round, 0, -90);
    path.lineTo(edge.left() + round, edge.bottom());
    path.arcTo(edge.left(), edge.bottom() - 2 * round, 2 * round, 2 * round, 270, -90);
    path.lineTo(edge.left(), edge.top() + round);
    path.arcTo(edge.left(), edge.top(), 2 * round, 2 * round, 180, -90);
    path.lineTo(edge.center().x(), edge.top());

    constexpr double kWidth = 2.4;
    const double length = path.length();
    QPen pen(mix(m_mood, Qt::white, 0.25), kWidth);
    pen.setCapStyle(Qt::FlatCap);
    pen.setDashPattern({ share * length / kWidth, 2 * length / kWidth });   // one dash
    Layer layer(p, qMin(1.0, small));
    p.setPen(pen);
    p.drawPath(path);
    const QPointF head = path.pointAtPercent(path.percentAtLength(share * length));
    p.setPen(Qt::NoPen);
    p.setBrush(withAlpha(m_mood, 0.4));
    p.drawEllipse(head, 4.5, 4.5);
    p.setBrush(Qt::white);
    p.drawEllipse(head, 2.2, 2.2);
}

void Island::paintVisualizer(QPainter &p, const QRectF &r)
{
    // Decorative: Spotify plays the sound, we do not have the audio itself. Every bar is a sum of
    // two waves with its own tempo, so they never repeat together.
    const double level = m_calm ? 0 : m_play;
    if (level <= 0.01)
        return;
    constexpr int kBars = 54;
    const double left = r.center().x() - kBars * 7 / 2.0;
    const double bottom = r.bottom() - 5;
    QLinearGradient fill(0, bottom - 36, 0, bottom);
    fill.setColorAt(0, withAlpha(mix(m_mood, kAccent2, 0.35), 0.5));
    fill.setColorAt(1, withAlpha(m_mood, 0.16));
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    for (int i = 0; i < kBars; ++i) {
        const double a = std::sin(m_spin * (3.1 + (i * 37 % 11) * 0.31) + i * 1.7);
        const double b = std::sin(m_spin * (5.3 + (i * 53 % 7) * 0.45) + i * 0.6);
        // Higher in the middle, lower towards the ends.
        const double shape = 0.45 + 0.55 * std::sin(M_PI * (i + 0.5) / kBars);
        const double h = 3 + 31 * level * shape * std::pow(0.5 + 0.25 * (a + b), 1.6);
        p.drawRoundedRect(QRectF(left + i * 7, bottom - h, 4, h), 2, 2);
    }
}

void Island::paintCompact(QPainter &p, const QRectF &r)
{
    // The cover is a vinyl record: round and spinning.
    const QRectF disc(r.x() + 7, r.center().y() - 14, 28, 28);
    paintCover(p, disc, 14, m_spin * 360 / 9);
    p.setPen(Qt::NoPen);
    p.setBrush(withAlpha(kBackground, 0.85));
    if (!m_cover.isNull())
        p.drawEllipse(disc.center(), 3, 3);

    const QRectF text(r.x() + 45, r.y(), r.width() - 92, r.height());
    if (m_volumeAlpha > 0) {
        Layer layer(p, m_volumeAlpha);
        paintIcon(p, m_state.volume == 0 ? Icon::Muted : Icon::Volume, { text.x(), r.center().y() - 7, 14, 14 }, kText);
        const QRectF track(text.x() + 22, r.center().y() - 2.5, text.width() - 64, 5);
        p.setPen(Qt::NoPen);
        p.setBrush(withAlpha(Qt::white, 0.15));
        p.drawRoundedRect(track, 2.5, 2.5);
        p.setBrush(m_mood);
        p.drawRoundedRect(QRectF(track.topLeft(), QSizeF(track.width() * m_shownVolume, 5)), 2.5, 2.5);
        paintText(p, text, QStringLiteral("%1%").arg(qRound(m_shownVolume * 100)), 11, false, kDim, Qt::AlignRight);
    }
    if (m_volumeAlpha < 1) {
        Layer layer(p, 1 - m_volumeAlpha);
        if (!m_message.isEmpty())
            paintText(p, text, m_message, 13, true, kText);
        else if (!m_loginPrompt.isEmpty())
            paintText(p, text, m_loginPrompt, 13, true, kText);
        else if (m_state.title.isEmpty())
            paintText(p, text, QStringLiteral("Surplay"), 13, true, kText);
        else
            paintMarquee(p, text, m_state.title + QStringLiteral("  ·  ") + m_state.artists, 13);
    }
    paintEqualizer(p, { r.right() - 34, r.center().y() + 7 });
}

void Island::paintPeek(QPainter &p, const QRectF &r)
{
    paintCover(p, { r.x() + 10, r.y() + 10, 52, 52 }, 14);
    const double x = r.x() + 74, w = r.width() - 74 - 48;
    paintText(p, { x, r.y() + 11, w, 13 }, QStringLiteral("NOW PLAYING"), 9, true, m_mood, Qt::AlignLeft, 1.4);
    paintText(p, { x, r.y() + 25, w, 20 }, m_state.title, 14, true, kText);
    paintText(p, { x, r.y() + 45, w, 16 }, m_state.artists, 11, false, kDim);
    paintEqualizer(p, { r.right() - 38, r.center().y() + 7 });
}

void Island::paintFull(QPainter &p, const QRectF &r)
{
    p.save();
    p.translate(r.topLeft());
    const double x = 140, w = 342;
    const bool hasTrack = !m_state.title.isEmpty();
    const bool hasLike = m_state.like != IslandState::Like::Unknown;

    // The cover grows a little under the cursor and shows that it opens Spotify.
    const QRectF cover = controlRect(Cover);
    const double coverHot = m_hover.value(Cover);
    {
        Layer layer(p, 1);
        scaleAround(p, cover.center(), 1 + 0.05 * coverHot);
        paintCover(p, cover, 20);
        if (coverHot > 0) {
            Layer over(p, coverHot);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 120));
            p.drawRoundedRect(cover, 20, 20);
            paintIcon(p, Icon::Open, QRectF(cover.center() - QPointF(14, 14), QSizeF(28, 28)), kText);
        }
    }

    paintMarquee(p, { x, 15, hasLike ? w - 40 : w, 22 }, hasTrack ? m_state.title : QStringLiteral("Nothing is playing"), 16);
    paintText(p, { x, 38, hasLike ? w - 40 : w, 18 },
              !m_message.isEmpty() ? m_message : hasTrack ? m_state.artists : QStringLiteral("Choose a track in Spotify"),
              12, false, m_message.isEmpty() ? kDim : kError);

    // The heart pops when pressed.
    if (hasLike) {
        const bool liked = m_state.like == IslandState::Like::Yes;
        Layer layer(p, 1);
        scaleAround(p, controlRect(Like).center(), 1 + 0.45 * hump(m_likePop / kPopSeconds));
        paintButton(p, Like, liked ? Icon::Heart : Icon::HeartOutline, 18, liked);
    }

    // Device chip
    const QRectF chip = controlRect(Devices);
    p.setPen(Qt::NoPen);
    p.setBrush(m_panel == Devices ? withAlpha(m_mood, 0.4) : withAlpha(Qt::white, 0.07 + 0.08 * m_hover.value(Devices)));
    p.drawRoundedRect(chip, 11, 11);
    paintIcon(p, Icon::Speaker, { chip.x() + 8, chip.y() + 5, 12, 12 }, m_mood);
    paintText(p, chip.adjusted(26, 0, -8, 0),
              m_state.deviceName.isEmpty() ? QStringLiteral("Choose a device") : m_state.deviceName, 11, false, kText);

    if (m_state.volume >= 0) {
        paintIcon(p, m_state.volume == 0 ? Icon::Muted : Icon::Volume, { 374, 64, 14, 14 }, mix(kDim, kText, m_hover.value(Mute)));
        paintSlider(p, Volume, m_shownVolume);
    }

    paintSlider(p, Progress, m_state.durationMs > 0 ? double(progressMs()) / m_state.durationMs : 0);
    const int shown = m_pressed == Progress ? int(m_sliderShare * m_state.durationMs) : progressMs();
    paintText(p, { x, 105, w, 13 }, formatTime(shown), 10, false, kFaint);
    paintText(p, { x, 105, w, 13 },
              m_showRemaining ? QStringLiteral("-") + formatTime(m_state.durationMs - shown) : formatTime(m_state.durationMs),
              10, false, mix(kFaint, kText, m_hover.value(TimeLabel)), Qt::AlignRight);

    paintButton(p, Queue, Icon::Queue, 18, m_panel == Queue);
    paintButton(p, Sleep, Icon::Moon, 16, m_state.sleepMode != 0 || m_panel == Sleep);
    paintButton(p, Shuffle, Icon::Shuffle, 16, m_state.shuffle);
    paintButton(p, Previous, Icon::Previous, 20, false);
    paintButton(p, PlayPause, Icon::Play, 24, false);
    paintButton(p, Next, Icon::Next, 20, false);
    paintButton(p, Repeat, m_state.repeatMode == QLatin1String("track") ? Icon::RepeatOne : Icon::Repeat, 16,
                m_state.repeatMode != QLatin1String("off"));

    paintPanel(p);
    paintTimeBubble(p);
    p.restore();
}

void Island::paintPanel(QPainter &p)
{
    if (m_panel == None)
        return;
    const QList<Row> list = rows();
    for (int i = 0; i < list.size(); ++i) {
        const Row &row = list[i];
        // The rows slide in one after another.
        const double in = smooth((m_panelAge - i * 0.045) / 0.22);
        if (in <= 0)
            continue;
        Layer layer(p, in);
        p.translate((1 - in) * -16, 0);
        const QRectF r = controlRect(FirstRow + i);
        const double hot = row.clickable ? m_hover.value(FirstRow + i) : 0;
        if (hot > 0) {
            p.setPen(Qt::NoPen);
            p.setBrush(withAlpha(Qt::white, 0.1 * hot));
            p.drawRoundedRect(r, 10, 10);
        }
        const QColor color = row.active ? mix(m_mood, Qt::white, 0.2) : kText;
        paintIcon(p, row.icon, { r.x() + 10, r.y() + 9, 16, 16 }, row.active ? color : kDim);
        const double detail = row.detail.isEmpty() ? 0 : 170;
        paintText(p, r.adjusted(36, 0, -12 - detail, 0), row.text, 13, row.active, color);
        if (detail > 0)
            paintText(p, { r.right() - 12 - detail + 10, r.y(), detail - 10, r.height() }, row.detail, 11, false, kDim, Qt::AlignRight);
        else if (m_panel == Devices && row.active)
            paintEqualizer(p, { r.right() - 34, r.center().y() + 6 });
    }
}

void Island::paintTimeBubble(QPainter &p)
{
    // Where a click on the progress bar would jump to.
    const double alpha = m_pressed == Progress ? 1 : m_hover.value(Progress);
    if (alpha <= 0 || m_state.durationMs <= 0)
        return;
    const QRectF bar = controlRect(Progress);
    const double share = m_pressed == Progress ? m_sliderShare : sliderShare(Progress, m_mouse);
    const double x = qBound(bar.left() + 20, bar.left() + share * bar.width(), bar.right() - 20);
    Layer layer(p, alpha);
    const QRectF bubble(x - 20, bar.top() - 14 - 3 * alpha, 40, 17);
    p.setPen(Qt::NoPen);
    p.setBrush(kText);
    p.drawRoundedRect(bubble, 8, 8);
    paintText(p, bubble, formatTime(int(share * m_state.durationMs)), 10, true, kBackground, Qt::AlignHCenter);
}

void Island::paintButton(QPainter &p, int control, Icon icon, double iconSize, bool active)
{
    const QRectF rect = controlRect(control);
    const bool main = control == PlayPause;
    const double hot = m_hover.value(control);
    const bool enabled = (control != Shuffle && control != Repeat) || m_state.hasPlayback;

    // A ring spreads from the button when it is pressed.
    for (const Ripple &r : m_ripples) {
        if (r.control != control)
            continue;
        const double t = r.age / kPopSeconds;
        const double size = rect.width() / 2 * (0.9 + 0.8 * (1 - std::pow(1 - t, 3)));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(withAlpha(main ? kText : m_mood, 0.8 * (1 - t)), 2));
        p.drawEllipse(rect.center(), size, size);
    }

    Layer layer(p, 1);
    scaleAround(p, rect.center(), 1 + 0.08 * hot - (m_pressed == control ? 0.1 : 0));
    p.setPen(Qt::NoPen);
    if (main) {
        p.setBrush(kText);
        p.drawEllipse(rect);
    } else if (hot > 0) {
        p.setBrush(withAlpha(Qt::white, 0.12 * hot));
        p.drawEllipse(rect);
    }
    const auto draw = [&](Icon which, double alpha, const QColor &color) {
        if (alpha <= 0)
            return;
        Layer fade(p, alpha);
        const double s = iconSize * (0.6 + 0.4 * alpha);
        paintIcon(p, which, { rect.center() - QPointF(s, s) / 2, QSizeF(s, s) }, color);
    };
    if (main) {   // one icon turns into the other
        draw(Icon::Play, 1 - m_playIcon, kBackground);
        draw(Icon::Pause, m_playIcon, kBackground);
        return;
    }
    const QColor bright = mix(m_mood, Qt::white, 0.2);
    draw(icon, 1, !enabled ? withAlpha(kFaint, 0.5) : active ? bright : mix(kDim, kText, hot));
    if (active && control != Like) {   // a dot, so the state is visible not only by colour
        p.setBrush(bright);
        p.drawEllipse(QPointF(rect.center().x(), rect.bottom() - 1), 1.6, 1.6);
    }
}

void Island::paintCover(QPainter &p, const QRectF &r, double radius, double angle)
{
    p.setPen(Qt::NoPen);
    const auto picture = [&](const QPixmap &pixmap, double opacity) {
        if (opacity <= 0)
            return;
        Layer layer(p, opacity);
        if (pixmap.isNull()) {
            p.setBrush(QColor(0x1c, 0x1c, 0x26));
            p.drawRoundedRect(r, radius, radius);
            const double s = r.width() * 0.45;
            paintIcon(p, Icon::Music, { r.center() - QPointF(s, s) / 2, QSizeF(s, s) }, kFaint);
            return;
        }
        if (angle != 0) {
            p.translate(r.center());
            p.rotate(std::fmod(angle, 360));
            p.translate(-r.center());
        }
        // A picture as a brush: the rounded corners come out smooth, unlike with a clip path.
        QBrush brush(pixmap);
        const double scale = r.width() / pixmap.width();
        brush.setTransform(QTransform(scale, 0, 0, scale, r.x(), r.y()));
        p.setBrush(brush);
        p.drawRoundedRect(r, radius, radius);
    };
    if (m_coverFade < 1)
        picture(m_oldCover, 1);
    picture(m_cover, smooth(m_coverFade));
}

void Island::paintEqualizer(QPainter &p, QPointF bottomLeft)
{
    p.setPen(Qt::NoPen);
    p.setBrush(withAlpha(mix(m_mood, Qt::white, 0.12), 0.35 + 0.65 * m_play));
    for (int i = 0; i < 4; ++i) {
        const double wave = 0.5 + 0.25 * (std::sin(m_beat * (6.1 + i * 1.3) + i * 2) + std::sin(m_beat * (9.7 - i * 0.9) + i));
        const double h = 4 + 11 * wave * m_play;
        p.drawRoundedRect(QRectF(bottomLeft.x() + i * 5, bottomLeft.y() - h, 3, h), 1.5, 1.5);
    }
}

void Island::paintSlider(QPainter &p, int control, double share)
{
    const QRectF r = controlRect(control);
    const double hot = m_pressed == control ? 1 : m_hover.value(control);
    if (m_pressed == control)
        share = m_sliderShare;
    const double h = 4 + 2 * hot, y = r.center().y() - h / 2, filled = r.width() * qBound(0.0, share, 1.0);
    p.setPen(Qt::NoPen);
    p.setBrush(withAlpha(Qt::white, 0.16));
    p.drawRoundedRect(QRectF(r.x(), y, r.width(), h), h / 2, h / 2);
    QLinearGradient fill(r.x(), 0, r.x() + qMax(1.0, filled), 0);
    fill.setColorAt(0, mix(kText, m_mood, 0.35 + 0.65 * hot));
    fill.setColorAt(1, mix(kText, m_mood, 0.3 * hot));
    p.setBrush(fill);
    p.drawRoundedRect(QRectF(r.x(), y, filled, h), h / 2, h / 2);
    if (hot > 0) {
        const QPointF knob(r.x() + filled, r.center().y());
        p.setBrush(withAlpha(m_mood, 0.3 * hot));
        p.drawEllipse(knob, 10 * hot, 10 * hot);
        p.setBrush(kText);
        p.drawEllipse(knob, 6 * hot, 6 * hot);
    }
}

void Island::paintIcon(QPainter &p, Icon icon, const QRectF &r, const QColor &color)
{
    p.save();
    p.translate(r.topLeft());
    p.scale(r.width() / 24, r.height() / 24);
    p.fillPath(iconPath(icon), color);
    p.restore();
}

void Island::paintText(QPainter &p, const QRectF &r, const QString &text, int px, bool bold,
                       const QColor &color, Qt::Alignment align, double spacing)
{
    QFont f = font();
    f.setPixelSize(px);
    f.setBold(bold);
    if (spacing > 0)
        f.setLetterSpacing(QFont::AbsoluteSpacing, spacing);
    p.setFont(f);
    p.setPen(color);
    p.drawText(r, int(align | Qt::AlignVCenter) | Qt::TextSingleLine,
               QFontMetricsF(f).elidedText(text, Qt::ElideRight, r.width()));
}

void Island::paintMarquee(QPainter &p, const QRectF &r, const QString &text, int px)
{
    // A title that does not fit slowly scrolls to its end and back.
    QFont f = font();
    f.setPixelSize(px);
    f.setBold(true);
    const double extra = QFontMetricsF(f).horizontalAdvance(text) + 8 - r.width();
    const double travel = extra * 0.028, wait = 1.8, stay = 1.2;
    const double t = extra <= 8 ? 0 : std::fmod(m_marquee, wait + travel + stay + travel);
    const double shift = t < wait                     ? 0
                         : t < wait + travel          ? smooth((t - wait) / travel)
                         : t < wait + travel + stay   ? 1
                                                      : 1 - smooth((t - wait - travel - stay) / travel);
    if (shift <= 0) {
        paintText(p, r, text, px, true, kText);
        return;
    }
    // The edges fade out instead of cutting letters in half.
    const double fade = qMin(0.2, 14 / r.width());
    QLinearGradient ink(r.left(), 0, r.right(), 0);
    ink.setColorAt(0, withAlpha(kText, 0));
    ink.setColorAt(fade, kText);
    ink.setColorAt(1 - fade, kText);
    ink.setColorAt(1, withAlpha(kText, 0));
    p.save();
    p.setClipRect(r, Qt::IntersectClip);
    p.setFont(f);
    p.setPen(QPen(QBrush(ink), 1));
    p.drawText(QRectF(r.x() - shift * extra, r.y(), r.width() + extra + 8, r.height()),
               int(Qt::AlignLeft | Qt::AlignVCenter) | Qt::TextSingleLine, text);
    p.restore();
}
