#include "Island.h"
#include "IslandStyle.h"

#include "core/CoverColor.h"
#include "platform/InputShape.h"
#include "platform/TopBarController.h"

#include <QApplication>
#include <QMouseEvent>
#include <QScreen>
#include <QTimerEvent>
#include <QWheelEvent>

#include <cmath>
#include <utility>

using namespace style;

namespace {
constexpr int kLineSlack = 10;    // the line is only 6 px tall: make it easier to hit
constexpr int kDragThreshold = 6;

constexpr int kExpandDelayMs = 150;    // ignore the cursor just passing by
constexpr int kCollapseDelayMs = 300;
constexpr int kPeekMs = 3200;
constexpr int kMessageMs = 6000;
constexpr int kVolumeMs = 1200;
constexpr int kSeekDelayMs = 350;      // a turn of the wheel is many steps: seek once at the end
constexpr int kSeekStepMs = 5000;

// How often a frame is painted.
constexpr int kMoveFrameMs = 16;       // something moves: a transition, sparks, a ripple
constexpr int kFullFrameMs = 25;       // only the "music is playing" effects, mini player
constexpr int kSmallFrameMs = 33;      // the same, capsule
constexpr int kCalmFrameMs = 200;      // the calm mode: the equalizer and the progress

constexpr int kSleepModes[] = { 15, 30, 60, Island::kSleepAtTrackEnd, 0 };
}

Island::Island(TopBarController &place, QWidget *parent)
    : QWidget(parent)
    , m_place(place)
    , m_mood(kAccent)
    , m_oldMood(kAccent)
    , m_newMood(kAccent)
    , m_size(kLineSize)
{
    // Tool: not in the taskbar or Alt+Tab; frameless; above all windows; does not take focus.
    // On X11/XWayland also BypassWindowManagerHint: the window manager leaves the window alone
    // (like popup menus), so it stays where we put it, on all workspaces.
    Qt::WindowFlags flags = Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                            | Qt::WindowDoesNotAcceptFocus | Qt::NoDropShadowWindowHint;
    if (TopBarController::canPlaceWindows())
        flags |= Qt::BypassWindowManagerHint;
    setWindowFlags(flags);
    setWindowTitle(QStringLiteral("Surplay"));
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setMouseTracking(true);

    m_view = m_place.isHidden() ? View::Line : View::Compact;

    connect(&m_place, &TopBarController::hiddenChanged, this, &Island::updateView);
    // The resolution or the GNOME panel changed, or another monitor became the main one.
    const auto watch = [this](QScreen *screen) {
        if (screen)
            connect(screen, &QScreen::availableGeometryChanged, this, &Island::resizeWindow,
                    Qt::UniqueConnection);
        resizeWindow();
    };
    connect(qApp, &QGuiApplication::primaryScreenChanged, this, watch);
    watch(QGuiApplication::primaryScreen());
}

int Island::coverSizePx()
{
    return int(std::ceil(kBigCover * 1.06 * qApp->devicePixelRatio()));
}

// ---------------- Data ----------------

void Island::setState(const IslandState &state)
{
    const bool trackChanged = state.trackId != m_state.trackId && !state.trackId.isEmpty();
    const bool started = state.isPlaying && !m_state.isPlaying;
    if (state.title != m_state.title)
        m_marquee = 0;
    if (!trackChanged && state.like == IslandState::Like::Yes && m_state.like == IslandState::Like::No)
        m_likePop = 0;

    const int seekingTo = progressMs();
    m_state = state;
    if (m_seekTimer.isActive() && !trackChanged)
        m_state.progressMs = seekingTo;   // the wheel is still turning: do not jump back
    m_stateClock.start();

    if (trackChanged) {
        m_seekTimer.stop();
        // "Now playing"; not when the island is tucked away (it was hidden on purpose).
        if (!m_expanded && !m_place.isHidden() && !m_place.isDragging())
            m_peekTimer.start(kPeekMs, this);
        celebrate();
    } else if (started && m_view != View::Line) {
        m_shine = 0;
    }
    updateView();
    kick();
}

void Island::setCover(const QImage &cover)
{
    // The old picture stays below and the new one fades in over it.
    m_oldCover = std::exchange(m_cover, QPixmap::fromImage(cover));
    m_oldBackdrop = std::exchange(m_backdrop, blurredBackdrop(cover));
    const QColor mood = dominantColor(cover);
    m_oldMood = m_mood;
    m_newMood = mood.isValid() ? mood : kAccent;
    m_coverFade = 0;
    kick();
}

void Island::setLoginPrompt(const QString &text)
{
    if (m_loginPrompt == text)
        return;
    m_loginPrompt = text;
    if (!text.isEmpty())
        m_expanded = false;
    updateView();
}

void Island::showMessage(const QString &text)
{
    m_message = text;
    if (text.isEmpty())
        m_messageTimer.stop();
    else
        m_messageTimer.start(kMessageMs, this);
    updateView();
}

void Island::setCalm(bool calm)
{
    m_calm = calm;
    kick();
}

int Island::progressMs() const
{
    qint64 ms = m_state.progressMs;
    if (m_state.isPlaying && m_stateClock.isValid())
        ms += m_stateClock.elapsed();
    return int(m_state.durationMs > 0 ? qMin<qint64>(ms, m_state.durationMs) : ms);
}

QList<Island::Row> Island::rows() const
{
    QList<Row> list;
    switch (m_panel) {
    case Devices:
        for (const IslandState::Device &d : m_state.devices)
            list.append({ Icon::Speaker, d.name, {}, d.isActive });
        if (list.isEmpty())
            list.append({ Icon::Speaker, QStringLiteral("No devices: open Spotify on your phone or computer"), {}, false, false });
        break;
    case Queue:
        for (const IslandState::QueueItem &q : m_state.queue)
            list.append({ Icon::Music, q.title, q.artists, false, false });
        if (list.isEmpty())
            list.append({ Icon::Queue, QStringLiteral("Nothing is up next"), {}, false, false });
        break;
    case Sleep:
        for (const int mode : kSleepModes) {
            const bool active = mode == m_state.sleepMode;
            QString detail;
            if (active && mode > 0 && m_state.sleepAt.isValid())
                detail = formatTime(int(QDateTime::currentDateTime().msecsTo(m_state.sleepAt))) + QStringLiteral(" left");
            list.append({ active ? Icon::Check : Icon::Moon,
                          mode == 0                  ? QStringLiteral("Sleep timer off")
                          : mode == kSleepAtTrackEnd ? QStringLiteral("Stop at the end of the track")
                                                     : QStringLiteral("Stop in %1 minutes").arg(mode),
                          detail, active });
        }
        break;
    }
    return list;
}

// ---------------- View and window ----------------

QSize Island::sizeFor(View view) const
{
    switch (view) {
    case View::Line: return kLineSize;
    case View::Peek: return kPeekSize;
    case View::Full:
        return m_panel == None ? kFullSize
                               : kFullSize + QSize(0, int(rows().size()) * kRowHeight + 14);
    case View::Compact: break;
    }
    if (!m_message.isEmpty())
        return { 460, 42 };
    return { m_state.title.isEmpty() && m_loginPrompt.isEmpty() ? 210 : 320, 42 };
}

void Island::updateView()
{
    if (!m_expanded)
        m_panel = None;
    const View old = m_view;
    m_view = m_expanded                                       ? View::Full
             : m_place.isHidden() && !m_place.isDragging()
                       && m_loginPrompt.isEmpty()             ? View::Line   // a login request must be seen
             : m_peekTimer.isActive() && !m_state.title.isEmpty() ? View::Peek
                                                              : View::Compact;
    m_size.setTarget(sizeFor(m_view));
    resizeWindow();
    kick();
    if (m_view != old)
        emit viewChanged();
}

QRect Island::screenArea() const
{
    const QScreen *screen = QGuiApplication::primaryScreen();
    return screen ? screen->availableGeometry() : QRect(0, 0, 1280, 720);
}

void Island::resizeWindow()
{
    // The window always has room for the mini player with a panel, even while only the small capsule
    // is painted. Resizing a window makes the compositor show it empty for a moment: a visible blink
    // each time the island opens or closes.
    const QSizeF size = m_size.size().expandedTo(m_size.target());
    m_canvas = m_canvas.expandedTo(kFullSize + QSize(0, int(std::size(kSleepModes)) * kRowHeight + 14))
                   .expandedTo(m_size.target().toSize());
    const int width = m_canvas.width() + 2 * kSide;
    const int height = m_canvas.height() + kTop + kBottom;

    const QRect area = screenArea();
    m_windowCenterX = m_place.centerX(m_canvas.width(), area);
    const QRect target(m_windowCenterX - width / 2, m_place.top(area) + kGap - kTop, width, height);
    if (geometry() != target)
        setGeometry(target);

    // The margin is only for looks: the mouse goes through it to the windows below.
    QRectF touchable = hoverZone();
    const QSizeF grow = (size - capsuleRect().size()) / 2;
    touchable.adjust(-grow.width(), 0, grow.width(), 2 * grow.height());
    const QRect shape = touchable.toAlignedRect();
    if (isVisible() && shape != m_inputShape) {
        m_inputShape = shape;
        setInputShape(windowHandle(), shape);
    }
}

QRectF Island::capsuleRect() const
{
    // Near a screen edge a wide capsule has to shift aside, a narrow one does not. So the centre
    // depends on the current width, otherwise the capsule would jump during the animation.
    const QSizeF size = m_size.size();
    const int center = m_place.centerX(int(std::ceil(size.width())), screenArea());
    const double x = width() / 2.0 + (center - m_windowCenterX) - size.width() / 2;
    return { QPointF(x, kTop), size };
}

QRectF Island::hoverZone() const
{
    // The margin around the capsule does not count: the island must not open when the cursor is
    // only near it.
    QRectF zone = capsuleRect();
    if (m_view == View::Line)
        zone.adjust(-kLineSlack, 0, kLineSlack, kLineSlack);
    // At the top of the screen the strip above it does count: "throwing" the mouse against the
    // screen edge works.
    const QRect area = screenArea();
    const int above = m_place.top(area) + kGap - area.y();
    if (above <= 12)
        zone.setTop(zone.top() - qMax(0, above));
    return zone;
}

void Island::showEvent(QShowEvent *)
{
    // Grows out of a thin line.
    m_size.jumpTo(kLineSize);
    m_inputShape = {};
    updateView();
}

void Island::hideEvent(QHideEvent *)
{
    m_expanded = m_hovered = false;
    m_expandTimer.stop();
    m_collapseTimer.stop();
    m_frameTimer.stop();
}

// ---------------- Animation ----------------

void Island::kick()
{
    if (!isVisible())
        return;
    if (!m_frameTimer.isActive())
        m_frameClock.start();   // the pause was not a frame
    if (m_frameMs != kMoveFrameMs || !m_frameTimer.isActive()) {
        m_frameMs = kMoveFrameMs;
        m_frameTimer.start(m_frameMs, Qt::PreciseTimer, this);
    }
    requestFrame();
}

void Island::requestFrame()
{
    const QSizeF size = m_size.size().expandedTo(m_size.target());
    const double x = capsuleRect().center().x();
    const QRect now = QRectF(x - size.width() / 2 - kSide, 0, size.width() + 2 * kSide,
                             size.height() + kTop + kBottom).toAlignedRect();
    update(now | m_painted);   // together with the last frame: it has to be wiped
    m_painted = now;
}

void Island::celebrate()
{
    if (m_view == View::Line || !isVisible())
        return;
    m_flash = 0;
    m_shine = 0;
    m_sparks.burstAround(capsuleRect(), 60, m_mood);
}

void Island::tick()
{
    const double dt = qMin(0.05, double(m_frameClock.restart()) / 1000);
    bool moving = false;
    // Moves a value towards its target: fast at first, then slower and slower.
    const auto ease = [&](double &value, double target, double seconds) {
        if (std::abs(target - value) < 0.004) {
            value = target;
            return;
        }
        value += (target - value) * (1 - std::exp(-dt / seconds));
        moving = true;
    };
    const auto age = [&](double &seconds, double until) {
        if (seconds < until) {
            seconds += dt;
            moving = true;
        }
    };

    if (m_size.isMoving()) {
        m_size.step(dt);
        moving = true;
        if (!m_size.isMoving())
            resizeWindow();   // settled: the mouse area can shrink to the final size
    }
    for (int i = 0; i < 4; ++i)
        ease(m_viewAlpha[i], int(m_view) == i, int(m_view) == i ? 0.08 : 0.06);
    ease(m_play, m_state.isPlaying, 0.45);
    ease(m_playIcon, m_state.isPlaying, 0.06);
    ease(m_volumeAlpha, m_volumeTimer.isActive() && m_state.volume >= 0, 0.06);
    ease(m_shownVolume, qMax(0, m_state.volume) / 100.0, 0.07);
    if (m_coverFade < 1) {
        m_coverFade = qMin(1.0, m_coverFade + dt / 0.5);
        m_mood = mix(m_oldMood, m_newMood, smooth(m_coverFade));
        moving = true;
        if (m_coverFade >= 1)
            m_oldCover = m_oldBackdrop = QPixmap();   // free the memory
    }
    if (m_hot != None)
        m_hover.insert(m_hot, m_hover.value(m_hot));
    m_hover.removeIf([&](QHash<int, double>::iterator it) {
        ease(it.value(), it.key() == m_hot, 0.06);
        return it.value() == 0;
    });
    for (Ripple &r : m_ripples)
        r.age += dt;
    m_ripples.removeIf([](const Ripple &r) { return r.age > kPopSeconds; });
    if (!m_sparks.isEmpty())
        m_sparks.step(dt);
    moving = moving || !m_ripples.isEmpty() || !m_sparks.isEmpty();
    age(m_flash, 1.4);
    age(m_shine, 0.9);
    age(m_likePop, kPopSeconds);
    if (m_panel != None)
        age(m_panelAge, 0.8);

    m_beat += dt * m_play;
    if (!m_calm) {
        m_spin += dt * m_play;
        if (m_state.isPlaying)
            m_marquee += dt;
    }

    // The next frame: soon if something moves, later if only the music effects run, never otherwise.
    const bool playing = m_state.isPlaying && m_loginPrompt.isEmpty() && m_view != View::Line;
    const bool countdown = m_panel == Sleep && m_state.sleepMode > 0;
    const int ms = moving                  ? kMoveFrameMs
                   : playing && !m_calm    ? (m_view == View::Full ? kFullFrameMs : kSmallFrameMs)
                   : playing || countdown  ? kCalmFrameMs
                                           : 0;
    if (ms == 0)
        m_frameTimer.stop();
    else if (ms != m_frameMs)
        m_frameTimer.start(ms, ms == kCalmFrameMs ? Qt::CoarseTimer : Qt::PreciseTimer, this);
    m_frameMs = ms;
    requestFrame();
}

void Island::timerEvent(QTimerEvent *event)
{
    const int id = event->timerId();
    if (id == m_frameTimer.timerId()) {
        tick();
    } else if (id == m_expandTimer.timerId()) {
        m_expandTimer.stop();
        m_peekTimer.stop();
        m_expanded = m_loginPrompt.isEmpty();
        updateView();
    } else if (id == m_collapseTimer.timerId()) {
        m_collapseTimer.stop();
        m_expanded = false;
        updateView();
    } else if (id == m_peekTimer.timerId()) {
        m_peekTimer.stop();
        updateView();
    } else if (id == m_messageTimer.timerId()) {
        showMessage({});
    } else if (id == m_volumeTimer.timerId()) {
        m_volumeTimer.stop();
        kick();
    } else if (id == m_seekTimer.timerId()) {
        m_seekTimer.stop();
        emit seekRequested(progressMs());
    }
}

// ---------------- Mouse ----------------

void Island::enterEvent(QEnterEvent *event) { updateHover(event->position()); }

void Island::leaveEvent(QEvent *)
{
    if (!m_leftDown)
        updateHover({ -1000, -1000 });
}

void Island::updateHover(QPointF pos)
{
    m_mouse = pos;
    setHovered(hoverZone().contains(pos));

    const int hot = m_hovered ? controlAt(pos) : None;
    if (hot != m_hot) {
        m_hot = hot;
        const bool clickable = hot != None && (hot < FirstRow || rows().value(hot - FirstRow).clickable);
        setCursor(clickable || !m_loginPrompt.isEmpty() ? Qt::PointingHandCursor : Qt::ArrowCursor);
        kick();
    } else if (hot == Progress) {
        kick();   // the time bubble follows the cursor
    }
}

void Island::setHovered(bool hovered)
{
    if (m_hovered == hovered)
        return;
    m_hovered = hovered;
    if (!hovered) {
        m_waitForLeave = false;
        m_expandTimer.stop();
        if (m_expanded)
            m_collapseTimer.start(kCollapseDelayMs, this);
    } else {
        m_collapseTimer.stop();
        if (!m_waitForLeave && !m_expanded && m_loginPrompt.isEmpty())
            m_expandTimer.start(kExpandDelayMs, this);
    }
}

void Island::mousePressEvent(QMouseEvent *event)
{
    if (!hoverZone().contains(event->position()))
        return;
    if (event->button() == Qt::RightButton) {
        emit playPauseRequested();
    } else if (event->button() == Qt::MiddleButton) {
        emit nextRequested();
    } else if (event->button() == Qt::LeftButton) {
        m_leftDown = true;
        m_pressGlobal = event->globalPosition().toPoint();
        m_pressed = controlAt(event->position());
        if (m_pressed == Progress || m_pressed == Volume)
            m_sliderShare = sliderShare(m_pressed, event->position());
        else if (m_pressed != None && m_pressed <= Like)
            m_ripples.append({ m_pressed, 0 });
        kick();
    }
}

void Island::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_leftDown) {
        updateHover(event->position());
        return;
    }
    m_mouse = event->position();
    if (m_pressed == Progress || m_pressed == Volume) {   // moving a slider, not the island
        m_sliderShare = sliderShare(m_pressed, event->position());
        kick();
        return;
    }

    const QPoint cursor = event->globalPosition().toPoint();
    if (!m_place.isDragging()) {
        if (!TopBarController::canPlaceWindows()
            || (cursor - m_pressGlobal).manhattanLength() < kDragThreshold)
            return;
        // Picked up: from now on it is a drag, not a click. The compact capsule is lighter to carry.
        m_pressed = None;
        const QRect area = screenArea();
        m_place.beginDrag(m_pressGlobal,
                          { m_place.centerX(int(m_size.size().width()), area), m_place.top(area) });
        m_expandTimer.stop();
        m_collapseTimer.stop();
        m_peekTimer.stop();
        m_expanded = false;
        m_hot = None;
        setCursor(Qt::ClosedHandCursor);
        updateView();
    }
    m_place.dragTo(cursor, screenArea());
    resizeWindow();
}

void Island::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_leftDown)
        return;
    m_leftDown = false;
    const int pressed = std::exchange(m_pressed, int(None));

    if (m_place.isDragging()) {
        m_place.endDrag(screenArea());
        // The cursor is still on the island. It should not open right away (you have just put it
        // down, maybe hid it): first the cursor has to leave, then come back.
        m_waitForLeave = true;
        m_hovered = true;
        setCursor(Qt::ArrowCursor);
        updateView();
        return;
    }

    if (pressed == Progress) {
        m_state.progressMs = int(m_sliderShare * m_state.durationMs);
        m_stateClock.start();
        emit seekRequested(m_state.progressMs);
    } else if (pressed == Volume) {
        m_state.volume = qRound(m_sliderShare * 100);
        m_shownVolume = m_sliderShare;
        emit volumeRequested(m_state.volume);
    } else if (!m_loginPrompt.isEmpty()) {
        if (capsuleRect().contains(event->position()))
            emit loginRequested();
    } else if (pressed != None && pressed == controlAt(event->position())) {
        click(pressed);
    }
    updateHover(event->position());
    kick();
}

void Island::click(int control)
{
    switch (control) {
    case PlayPause: emit playPauseRequested(); break;
    case Previous: emit previousRequested(); break;
    case Next: emit nextRequested(); break;
    case Shuffle: emit shuffleRequested(); break;
    case Repeat: emit repeatRequested(); break;
    case Like: emit likeRequested(); break;
    case Cover: emit openRequested(); break;
    case TimeLabel: m_showRemaining = !m_showRemaining; break;
    case Mute:
        if (m_state.volume > 0)
            m_volumeBeforeMute = m_state.volume;
        m_state.volume = m_state.volume > 0 ? 0 : m_volumeBeforeMute;
        emit volumeRequested(m_state.volume);
        break;
    case Devices:
    case Queue:
    case Sleep: setPanel(m_panel == control ? int(None) : control); break;
    default: clickRow(control - FirstRow);
    }
}

void Island::setPanel(int panel)
{
    m_panel = panel;
    m_panelAge = 0;
    if (panel == Devices)
        emit devicesNeeded();
    else if (panel == Queue)
        emit queueNeeded();
    updateView();
}

void Island::clickRow(int index)
{
    const QList<Row> list = rows();
    if (index < 0 || index >= list.size() || !list[index].clickable)
        return;
    if (m_panel == Devices) {
        const IslandState::Device device = m_state.devices.value(index);
        if (!device.isActive && !device.id.isEmpty())
            emit deviceRequested(device.id);
    } else if (m_panel == Sleep) {
        emit sleepRequested(kSleepModes[index]);
    }
    setPanel(None);
}

void Island::wheelEvent(QWheelEvent *event)
{
    // A touchpad sends many small steps: act once per wheel notch (120 units).
    m_wheel += event->angleDelta().y();
    const int notches = m_wheel / 120;
    m_wheel -= notches * 120;
    if (notches == 0 || !m_hovered)
        return;
    if (m_hot == Progress) {
        m_state.progressMs = qBound(0, progressMs() + notches * kSeekStepMs, qMax(0, m_state.durationMs - 1000));
        m_stateClock.start();
        m_seekTimer.start(kSeekDelayMs, this);
    } else if (m_state.volume >= 0) {
        m_state.volume = qBound(0, m_state.volume + notches * 5, 100);
        m_volumeTimer.start(kVolumeMs, this);
        emit volumeRequested(m_state.volume);
    }
    kick();
}

// ---------------- Layout of the full view ----------------

QRectF Island::controlRect(int control) const
{
    // The cover with two buttons below it on the left; text, sliders and buttons on the right:
    // x = 140…482.
    const auto button = [](double centerX, double size, double centerY = 157) {
        return QRectF(centerX - size / 2, centerY - size / 2, size, size);
    };
    switch (control) {
    case Cover: return { 18, 18, kBigCover, kBigCover };
    case Queue: return button(46, 30);
    case Sleep: return button(94, 30);
    case Like: return button(468, 30, 30);
    case Devices: return { 140, 60, 210, 22 };
    case Mute: return { 369, 60, 24, 22 };
    case Volume: return { 396, 63, 86, 16 };
    case Progress: return { 140, 88, 342, 16 };
    case TimeLabel: return { 440, 104, 42, 15 };
    case Shuffle: return button(209, 30);
    case Previous: return button(255, 34);
    case PlayPause: return button(311, 42);
    case Next: return button(367, 34);
    case Repeat: return button(413, 30);
    default:
        return { 14, double(kFullSize.height() - 4 + (control - FirstRow) * kRowHeight), 472, kRowHeight };
    }
}

int Island::controlAt(QPointF pos) const
{
    if (m_view != View::Full || !m_loginPrompt.isEmpty())
        return None;
    pos -= capsuleRect().topLeft();
    for (int control = PlayPause; control < FirstRow; ++control) {
        if (!controlRect(control).contains(pos))
            continue;
        const bool missing = ((control == Volume || control == Mute) && m_state.volume < 0)
                             || ((control == Progress || control == TimeLabel) && m_state.durationMs <= 0)
                             || ((control == Shuffle || control == Repeat) && !m_state.hasPlayback)
                             || (control == Like && m_state.like == IslandState::Like::Unknown);
        return missing ? int(None) : control;
    }
    if (m_panel != None)
        for (int i = 0; i < rows().size(); ++i)
            if (controlRect(FirstRow + i).contains(pos))
                return FirstRow + i;
    return None;
}

double Island::sliderShare(int control, QPointF pos) const
{
    const QRectF r = controlRect(control).translated(capsuleRect().topLeft());
    return qBound(0.0, (pos.x() - r.x()) / r.width(), 1.0);
}
