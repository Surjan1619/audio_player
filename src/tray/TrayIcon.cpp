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
    setToolTip("Audio Player");

    // Right-click menu. At the top: what is playing and the controls (visible when there is a track).
    m_nowPlayingAction = m_menu->addAction(QString());
    m_nowPlayingAction->setEnabled(false);   // just a label, nothing to click
    m_previousAction = m_menu->addAction("⏮  Previous", this, &TrayIcon::previousRequested);
    m_playPauseAction = m_menu->addAction("▶  Play", this, &TrayIcon::playPauseRequested);
    m_nextAction = m_menu->addAction("⏭  Next", this, &TrayIcon::nextRequested);
    m_controlsSeparator = m_menu->addSeparator();
    setNowPlaying({}, {}, false);

    m_menu->addAction("Show / hide window", this, &TrayIcon::toggleWindowRequested);
    // Checkable item: turn the top bar on/off.
    m_topBarAction = m_menu->addAction("Top bar");
    m_topBarAction->setCheckable(true);
    connect(m_topBarAction, &QAction::toggled, this, &TrayIcon::topBarToggled);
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

void TrayIcon::setTopBarChecked(bool checked)
{
    const QSignalBlocker blocker(m_topBarAction);   // do not emit topBarToggled in response
    m_topBarAction->setChecked(checked);
}

void TrayIcon::setNowPlaying(const QString &title, const QString &artists, bool isPlaying)
{
    const bool hasTrack = !title.isEmpty();
    for (QAction *a : { m_nowPlayingAction, m_previousAction, m_playPauseAction, m_nextAction,
                        m_controlsSeparator })
        a->setVisible(hasTrack);

    if (!hasTrack) {
        setToolTip("Audio Player");
        return;
    }
    const QString line = artists.isEmpty() ? title : title + QStringLiteral(" — ") + artists;
    // Long titles in the menu are elided so the menu does not stretch across half the screen.
    m_nowPlayingAction->setText(line.size() > 60 ? line.left(57) + QStringLiteral("…") : line);
    m_playPauseAction->setText(isPlaying ? "⏸  Pause" : "▶  Play");
    setToolTip((isPlaying ? QStringLiteral("▶ ") : QStringLiteral("⏸ ")) + line);
}

void TrayIcon::onActivated(QSystemTrayIcon::ActivationReason reason)
{
    if (reason == QSystemTrayIcon::Trigger)
        emit toggleWindowRequested();
}

// The icon is drawn in code so the first stage does not depend on files and the SVG plugin.
// Later it will be replaced with a proper icon from resources/icons/.
QIcon TrayIcon::makeIcon()
{
    QPixmap pix(64, 64);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#8f72ff"));          // purple circle: the accent colour from Theme.qml
    p.drawEllipse(4, 4, 56, 56);

    p.setBrush(QColor("#ffffff"));          // white "play" triangle
    const QPointF play[] = { {26, 18}, {26, 46}, {48, 32} };
    p.drawPolygon(play, 3);

    return QIcon(pix);
}
