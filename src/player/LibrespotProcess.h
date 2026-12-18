#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// Our own Spotify Connect "speaker" on this computer.
//
// The Spotify Web API does not stream audio; it only controls devices. So that the program can
// play music without a phone or the official client, we run librespot next to it, an
// open-source Spotify Connect client (Rust). It shows up in the device list as
// "Audio Player (…)", and PlayerController moves playback to it.
//
// librespot is a separate PROCESS (not a thread): we start it with QProcess, read its output,
// restart it when it crashes and stop it when the program exits.
//
// librespot logs in with ITS OWN credentials, not our token:
//   • first run: librespot opens the browser itself (the --enable-oauth flag), you click
//     "Accept" once; it saves its credentials to ~/.cache/audio_player/audio_player/librespot/credentials.json;
//   • after that it logs in with that file, no browser needed.
// Why not our token: Spotify accepts credentials from a third-party app token only for
// some services, and rejects the Spotify Connect connection with INVALID_CREDENTIALS.
//
// Limitations: Premium is required; librespot is unofficial and may break for a while
// when Spotify changes its protocol (see docs/ARCHITECTURE.md → "Audio").
//
// Known issue (librespot issue #1649): Spotify refuses audio decryption keys to some accounts,
// more often new ones ("error audio key 0 1"). Then no track loads and librespot keeps
// skipping to the next one forever. We detect this: stop librespot, remember in the
// settings that it is disabled, and the program works as a remote for other devices.
// Re-enable: ./build/audio_player --enable-librespot
class LibrespotProcess : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")

    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY stateChanged)
    Q_PROPERTY(QString deviceName READ deviceName CONSTANT)

public:
    enum class State {
        NotInstalled,   // librespot not found
        Stopped,
        Starting,       // process started, waiting for login (possibly a confirmation in the browser)
        Running,        // logged in and ready to play
        Failed,         // several crashes in a row: gave up
        Disabled,       // disabled: Spotify does not give this account decryption keys (see below)
    };
    Q_ENUM(State)

    explicit LibrespotProcess(QObject *parent = nullptr);
    ~LibrespotProcess() override;

    State state() const { return m_state; }
    QString errorString() const { return m_errorString; }
    QString deviceName() const;

    // Path to librespot: PATH or ~/.cargo/bin (where `cargo install` puts it). Empty = not found.
    static QString findExecutable();

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();

    // Whether librespot is enabled in the settings (disabled automatically when keys are refused).
    static bool isEnabledInSettings();
    static void setEnabledInSettings(bool enabled);

signals:
    void stateChanged();

private:
    void launch();
    void onOutput();
    void onFinished(int exitCode, QProcess::ExitStatus status);
    void setState(State state, const QString &message = {});
    QString cacheDir() const;
    QString credentialsFile() const;

    QProcess m_process;
    QTimer m_restartTimer;
    QElapsedTimer m_uptime;      // how long the current run has been up
    QString m_executable;
    State m_state = State::Stopped;
    QString m_errorString;
    QByteArray m_outputBuffer;   // output arrives in chunks: collect it up to the end of a line
    int m_failures = 0;          // crashes in a row (for the delay before a restart)
    bool m_badCredentials = false;   // Spotify rejected the saved login: delete it and log in again
    int m_audioKeyErrors = 0;        // decryption key refusals during the current run
    bool m_stopping = false;     // we stopped the process ourselves: do not restart
};
