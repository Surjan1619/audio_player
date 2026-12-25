#include "TrayIcon.h"

#include <QAction>
#include <QMenu>
#include <QSignalBlocker>
#include <QPainter>
#include <QPixmap>

TrayIcon::TrayIcon(QObject *parent)
    : QSystemTrayIcon(parent)
    , m_menu(new QMenu)   // QMenu has no parent widget, so we delete it ourselves in the destructor
{
    setIcon(makeIcon());
    setToolTip("Surplay");

    // Right-click menu. At the top: what is playing and the controls (visible when there is a track).
    m_nowPlayingAction = m_menu->addAction(QString());
    m_nowPlayingAction->setEnabled(false);   // just a label, nothing to click
    m_previousAction = m_menu->addAction("⏮  Previous", this, &TrayIcon::previousRequested);
    m_playPauseAction = m_menu->addAction("▶  Play", this, &TrayIcon::playPauseRequested);
    m_nextAction = m_menu->addAction("⏭  Next", this, &TrayIcon::nextRequested);
    m_copyLinkAction = m_menu->addAction("Copy track link", this, &TrayIcon::copyLinkRequested);
    m_controlsSeparator = m_menu->addSeparator();
    setNowPlaying({}, {}, false);

    m_islandAction = m_menu->addAction("Show island");
    m_islandAction->setCheckable(true);
    connect(m_islandAction, &QAction::toggled, this, &TrayIcon::islandToggled);
    m_calmAction = m_menu->addAction("Calm animations");
    m_calmAction->setCheckable(true);
    connect(m_calmAction, &QAction::toggled, this, &TrayIcon::calmToggled);
    m_autostartAction = m_menu->addAction("Start at login");
    m_autostartAction->setCheckable(true);
    connect(m_autostartAction, &QAction::toggled, this, &TrayIcon::autostartToggled);
    m_loginAction = m_menu->addAction(QString(), this, [this] {
        if (m_loggedIn)
            emit logoutRequested();
        else
            emit loginRequested();
    });
    setLoggedIn(false);
    m_menu->addSeparator();
    m_menu->addAction("Quit", this, &TrayIcon::quitRequested);
    setContextMenu(m_menu);

    // Left click on the icon. Note: on GNOME with AppIndicator a left click
    // usually opens the menu too, and the activated signal may not arrive; that is fine.
    connect(this, &QSystemTrayIcon::activated, this, &TrayIcon::onActivated);
}

TrayIcon::~TrayIcon()
{
    delete m_menu;
}

void TrayIcon::setIslandChecked(bool checked)
{
    const QSignalBlocker blocker(m_islandAction);   // do not emit islandToggled in response
    m_islandAction->setChecked(checked);
}

void TrayIcon::setCalmChecked(bool checked)
{
    const QSignalBlocker blocker(m_calmAction);
    m_calmAction->setChecked(checked);
}

void TrayIcon::setAutostartChecked(bool checked)
{
    const QSignalBlocker blocker(m_autostartAction);
    m_autostartAction->setChecked(checked);
}

void TrayIcon::setLoggedIn(bool loggedIn)
{
    m_loggedIn = loggedIn;
    m_loginAction->setText(loggedIn ? "Log out" : "Log in to Spotify");
}

void TrayIcon::setNowPlaying(const QString &title, const QString &artists, bool isPlaying)
{
    const bool hasTrack = !title.isEmpty();
    for (QAction *a : { m_nowPlayingAction, m_previousAction, m_playPauseAction, m_nextAction,
                        m_copyLinkAction, m_controlsSeparator })
        a->setVisible(hasTrack);

    if (!hasTrack) {
        setToolTip("Surplay");
        return;
    }
    const QString line = artists.isEmpty() ? title : title + QStringLiteral(" — ") + artists;
    // Long titles in the menu are elided so the menu does not stretch across half the screen.
    m_nowPlayingAction->setText(line.size() > 60 ? line.left(57) + QStringLiteral("…") : line);
    m_playPauseAction->setText(isPlaying ? "⏸  Pause" : "▶  Play");
    // Every change goes to GNOME over D-Bus, so do not repeat the same text on each poll.
    const QString tip = (isPlaying ? QStringLiteral("▶ ") : QStringLiteral("⏸ ")) + line;
    if (toolTip() != tip)
        setToolTip(tip);
}

void TrayIcon::onActivated(QSystemTrayIcon::ActivationReason reason)
{
    if (reason == QSystemTrayIcon::Trigger)
        emit activateRequested();
}

// The icon is drawn in code: no files and no SVG plugin needed.
QIcon TrayIcon::makeIcon()
{
    QPixmap pix(64, 64);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#8f72ff"));          // purple circle: the accent colour of the island
    p.drawEllipse(4, 4, 56, 56);

    p.setBrush(QColor("#ffffff"));          // white "play" triangle
    const QPointF play[] = { {26, 18}, {26, 46}, {48, 32} };
    p.drawPolygon(play, 3);

    return QIcon(pix);
}
