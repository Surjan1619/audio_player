#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QtQml/qqmlregistration.h>

// The official Spotify client as a "speaker" in the background.
//
// A fallback for when librespot does not work (Spotify does not give it keys for your account):
// our program starts the installed Spotify (/usr/bin/spotify) itself, and PlayerController
// moves playback to it. The audio is played by the official client, fully within
// Spotify's rules. You control it through our program only.
//
// The cost: the official client is an embedded Chromium, 300–600 MB of memory.
//
// Behaviour:
//   • Spotify is already running (you started it): we start nothing and do not close it on exit;
//   • we started it: it is closed when our program exits (so it does not linger);
//   • window: the --minimized flag does not work on Linux (Spotify's own help says so), so
//     if xdotool is installed (`sudo apt install xdotool`), we minimize the window with it. Spotify runs
//     through XWayland, where minimizing other apps' windows is allowed; on pure Wayland it is not.
//   • you closed the Spotify window yourself: we do not restart it, that is what you wanted.
class SpotifyClientProcess : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")

    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool startedByUs READ startedByUs NOTIFY stateChanged)

public:
    enum class State {
        NotInstalled,   // spotify not found
        Stopped,
        Running,        // the process is running (ours or started by you)
    };
    Q_ENUM(State)

    explicit SpotifyClientProcess(QObject *parent = nullptr);
    ~SpotifyClientProcess() override;

    State state() const { return m_state; }
    bool startedByUs() const { return m_startedByUs; }

    // Device name under which the official client is visible in Spotify Connect (the computer name).
    static QString deviceName();

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();   // closes Spotify only if we started it

signals:
    void stateChanged();

private:
    static bool isAlreadyRunning();   // look for this user's "spotify" process in /proc
    void minimizeWindow();
    void setState(State state);

    QProcess m_process;
    QString m_executable;
    State m_state = State::Stopped;
    bool m_startedByUs = false;
};
