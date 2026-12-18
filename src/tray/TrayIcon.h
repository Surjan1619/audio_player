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

    // Set the "Top bar" check mark (without emitting the signal).
    void setTopBarChecked(bool checked);
    // What is playing: the icon tooltip, a menu line and the ⏯ button text.
    // An empty title means nothing is playing (the controls are hidden).
    void setNowPlaying(const QString &title, const QString &artists, bool isPlaying);

signals:
    void toggleWindowRequested();   // show/hide the main window
    void quitRequested();           // quit the program
    void topBarToggled(bool enabled);   // turn the "island" bar at the top of the screen on/off
    void previousRequested();
    void playPauseRequested();
    void nextRequested();

private:
    void onActivated(QSystemTrayIcon::ActivationReason reason);
    static QIcon makeIcon();

    QMenu *m_menu = nullptr;
    QAction *m_topBarAction = nullptr;
    QAction *m_nowPlayingAction = nullptr;   // the "Track - artist" line (not clickable)
    QAction *m_previousAction = nullptr;
    QAction *m_playPauseAction = nullptr;
    QAction *m_nextAction = nullptr;
    QAction *m_controlsSeparator = nullptr;
};
