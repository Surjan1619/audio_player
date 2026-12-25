#pragma once

#include <QSystemTrayIcon>

class QAction;
class QMenu;

// System tray icon (on Ubuntu: on the right of the top bar).
// The class only reports "the user wants X" through signals;
// whoever connects to them decides what to do (currently main.cpp).
class TrayIcon : public QSystemTrayIcon
{
    Q_OBJECT   // needed for signals/slots; processed by moc at build time

public:
    explicit TrayIcon(QObject *parent = nullptr);
    ~TrayIcon() override;

    // Set the "Show island" check mark (without emitting the signal).
    void setIslandChecked(bool checked);
    // Switches the item between "Log in to Spotify" and "Log out".
    void setLoggedIn(bool loggedIn);
    void setCalmChecked(bool checked);
    void setAutostartChecked(bool checked);
    // What is playing: the icon tooltip, a menu line and the ⏯ button text.
    // An empty title means nothing is playing (the controls are hidden).
    void setNowPlaying(const QString &title, const QString &artists, bool isPlaying);

signals:
    void activateRequested();       // left click: bring the island into view
    void quitRequested();           // quit the program
    void islandToggled(bool enabled);
    void calmToggled(bool calm);          // fewer animations
    void autostartToggled(bool enabled);  // start at login
    void copyLinkRequested();
    void loginRequested();
    void logoutRequested();
    void previousRequested();
    void playPauseRequested();
    void nextRequested();

private:
    void onActivated(QSystemTrayIcon::ActivationReason reason);
    static QIcon makeIcon();

    QMenu *m_menu = nullptr;
    QAction *m_islandAction = nullptr;
    QAction *m_calmAction = nullptr;
    QAction *m_autostartAction = nullptr;
    QAction *m_copyLinkAction = nullptr;
    QAction *m_loginAction = nullptr;
    bool m_loggedIn = false;
    QAction *m_nowPlayingAction = nullptr;   // the "Track - artist" line (not clickable)
    QAction *m_previousAction = nullptr;
    QAction *m_playPauseAction = nullptr;
    QAction *m_nextAction = nullptr;
    QAction *m_controlsSeparator = nullptr;
};
