#pragma once

#include "Effects.h"
#include "IconPath.h"

#include <QBasicTimer>
#include <QColor>
#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QPixmap>
#include <QString>
#include <QWidget>

class TopBarController;

// Everything the island shows. main.cpp fills it from PlayerController.
struct IslandState {
    struct Device {
        QString id;
        QString name;
        bool isActive = false;
    };
    struct QueueItem {
        QString title;
        QString artists;
    };
    enum class Like { Unknown, No, Yes };   // Unknown: the heart is not shown

    bool hasPlayback = false;
    bool isPlaying = false;
    QString trackId;
    QString title;       // empty: nothing is playing (or an ad)
    QString artists;
    QString deviceName;
    int durationMs = 0;
    int progressMs = 0;  // at the moment of setState(); the island counts on by itself
    int volume = -1;     // -1: the device does not allow changing it
    bool shuffle = false;
    QString repeatMode = QStringLiteral("off");   // "off", "context", "track"
    Like like = Like::Unknown;
    QList<Device> devices;
    QList<QueueItem> queue;
    int sleepMode = 0;   // minutes, kSleepAtTrackEnd or 0 (off)
    QDateTime sleepAt;   // when the music stops (for minutes)
};

// The floating island: the whole visible part of the program. Views:
//   Line:    tucked away at the top edge, a thin line;
//   Compact: a capsule with a spinning cover, the title and an equalizer;
//   Peek:    "Now playing" for 3 seconds after a track change;
//   Full:    on hover, a mini player; a panel (devices, queue, sleep timer) slides out below it.
//
// Mouse: wheel = volume (over the progress bar: seek), right button = pause/play, middle button =
// next track, press and drag = move (see TopBarController).
//
// It is a plain widget painted with QPainter: no QML engine and no GPU driver in the process.
// One timer drives all animations (see tick()). It runs fast while something moves, slower while
// only the "music is playing" effects are visible, and not at all when nothing moves: a paused or
// tucked-away island costs nothing.
//
// Island.cpp: state, mouse, layout, animation. IslandPaint.cpp: how it looks.
class Island : public QWidget
{
    Q_OBJECT

public:
    enum class View { Line, Compact, Peek, Full };
    static constexpr int kSleepAtTrackEnd = -1;

    explicit Island(TopBarController &place, QWidget *parent = nullptr);

    void setState(const IslandState &state);
    void setCover(const QImage &cover);
    // Not logged in (or logging in): the capsule shows this text, and a click emits loginRequested.
    // Empty: logged in, the player is shown.
    void setLoginPrompt(const QString &text);
    // A short message (an error) instead of the title for a few seconds.
    void showMessage(const QString &text);
    // Calm: no continuous effects (ring, glow, spinning, visualizer), only transitions.
    void setCalm(bool calm);

    View view() const { return m_view; }
    bool isQueueOpen() const { return m_panel == Queue; }
    int progressMs() const;
    QRectF capsuleRect() const;   // the visible shape, in window coordinates
    bool isAnimating() const { return m_frameTimer.isActive(); }
    static int coverSizePx();     // how large the cover needs to be, in device pixels

signals:
    void playPauseRequested();
    void nextRequested();
    void previousRequested();
    void shuffleRequested();
    void repeatRequested();
    void likeRequested();
    void openRequested();       // the cover was clicked: show the track in Spotify
    void seekRequested(int positionMs);
    void volumeRequested(int percent);
    void deviceRequested(const QString &id);
    void sleepRequested(int mode);   // see IslandState::sleepMode
    void devicesNeeded();       // the device list was opened: a fresh one is needed
    void queueNeeded();
    void loginRequested();
    void viewChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void timerEvent(QTimerEvent *event) override;

private:
    // Things to click in the full view. Devices, Queue and Sleep also name the panel they open.
    enum Control { None, PlayPause, Previous, Next, Shuffle, Repeat, Devices, Queue, Sleep, Like,
                   Cover, Mute, TimeLabel, Progress, Volume,
                   FirstRow };   // FirstRow + i: row i of the open panel

    struct Row {
        Icon icon;
        QString text;
        QString detail;
        bool active = false;
        bool clickable = true;
    };
    QList<Row> rows() const;                // the open panel
    void clickRow(int index);

    QSize sizeFor(View view) const;
    void updateView();                      // pick the view for the current situation
    void resizeWindow();                    // put the window in place; its size hardly ever changes
    void requestFrame();                    // repaint the capsule and its glow, not the whole window
    QRectF hoverZone() const;
    QRect screenArea() const;
    void updateHover(QPointF pos);
    void setHovered(bool hovered);
    void click(int control);
    void setPanel(int panel);

    QRectF controlRect(int control) const;  // relative to the capsule's top left corner
    int controlAt(QPointF pos) const;       // window coordinates
    double sliderShare(int control, QPointF pos) const;   // 0..1

    // Animation
    void kick();                            // something has to move: start the frame timer
    void tick();                            // one frame
    void celebrate();                       // a new track: flash, sparks, highlight

    // Painting (IslandPaint.cpp)
    void paintLine(QPainter &p, const QRectF &r);
    void paintCompact(QPainter &p, const QRectF &r);
    void paintPeek(QPainter &p, const QRectF &r);
    void paintFull(QPainter &p, const QRectF &r);
    void paintPanel(QPainter &p);
    void paintRing(QPainter &p, const QRectF &r, double radius);
    void paintVisualizer(QPainter &p, const QRectF &r);
    void paintCover(QPainter &p, const QRectF &r, double radius, double angle = 0);
    void paintEqualizer(QPainter &p, QPointF bottomLeft);
    void paintSlider(QPainter &p, int control, double share);
    void paintButton(QPainter &p, int control, Icon icon, double iconSize, bool active);
    void paintTimeBubble(QPainter &p);
    void paintIcon(QPainter &p, Icon icon, const QRectF &r, const QColor &color);
    void paintText(QPainter &p, const QRectF &r, const QString &text, int px, bool bold,
                   const QColor &color, Qt::Alignment align = Qt::AlignLeft, double spacing = 0);
    void paintMarquee(QPainter &p, const QRectF &r, const QString &text, int px);

    TopBarController &m_place;
    IslandState m_state;
    QElapsedTimer m_stateClock;   // time since setState(), to count the progress
    QString m_loginPrompt;
    QString m_message;
    bool m_calm = false;

    // The cover and what is made from it; m_old… fade out after a track change.
    QPixmap m_cover, m_oldCover, m_backdrop, m_oldBackdrop;
    QColor m_mood, m_oldMood, m_newMood;   // the main colour of the cover
    double m_coverFade = 1;       // 0: the old one, 1: the new one

    View m_view = View::Compact;
    SpringSize m_size;
    int m_windowCenterX = 0;      // screen X of the window's centre
    QSize m_canvas;               // the largest capsule so far: the window has room for it
    QRect m_inputShape;
    QRect m_painted;              // what the last frame covered

    bool m_hovered = false;       // the cursor is on the capsule (not just in the margin)
    bool m_expanded = false;
    int m_panel = None;           // Devices, Queue, Sleep or None
    bool m_waitForLeave = false;  // after a drag: do not expand until the cursor leaves
    int m_hot = None;             // the control under the cursor
    int m_pressed = None;
    bool m_leftDown = false;
    bool m_showRemaining = false; // the time label: the length or what is left
    QPointF m_mouse;
    QPoint m_pressGlobal;
    double m_sliderShare = 0;     // while dragging a slider
    int m_wheel = 0;
    int m_volumeBeforeMute = 50;

    // Animation state. Values from 0 to 1 ease towards their target.
    struct Ripple { int control; double age; };
    QElapsedTimer m_frameClock;
    double m_viewAlpha[4] = { 0, 0, 0, 0 };
    double m_play = 0;            // 1 while playing: the effects start and stop smoothly
    double m_playIcon = 0;        // 0: the play icon, 1: the pause icon
    double m_volumeAlpha = 0;     // the volume instead of the title
    double m_shownVolume = 0;
    double m_panelAge = 0;        // seconds since the panel was opened: rows slide in one by one
    double m_spin = 0;            // seconds of playing so far: drives the ring and the disc
    double m_beat = 0;            // likewise, for the equalizer (also in the calm mode)
    double m_marquee = 0;         // seconds since the title appeared
    double m_flash = 10;          // seconds since the last track change
    double m_shine = 10;          // seconds since the last highlight
    double m_likePop = 10;        // seconds since the heart was pressed
    QHash<int, double> m_hover;   // how much each control is highlighted
    QList<Ripple> m_ripples;
    Sparks m_sparks;
    SoftOutline m_shadow{ 18 }, m_glow{ 24 };

    QBasicTimer m_frameTimer;
    int m_frameMs = 0;
    QBasicTimer m_expandTimer, m_collapseTimer, m_peekTimer, m_messageTimer, m_volumeTimer, m_seekTimer;
};
