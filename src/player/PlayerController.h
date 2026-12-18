#pragma once

#include "spotify/Models.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

#include <functional>
#include <QtQml/qqmlregistration.h>

class SpotifyApi;
class SpotifyAuth;
namespace spotify { struct ApiError; }   // declared in SpotifyApi.h; a forward declaration is enough here

// The player "remote": what the UI works with (main window, top bar and tray).
//
// What it does:
//   • every few seconds asks Spotify what is playing (the Web API does not push events);
//   • between polls advances the track progress itself, so the bar moves smoothly;
//   • runs commands: play/pause, next/previous, seeking, volume, switching devices.
//
// Commands are "optimistic": the UI changes immediately (e.g. ⏸ → ▶), and half a second later
// we re-check the real state with Spotify. That makes the buttons feel instant.
class PlayerController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")

    // Track and device properties change together → one shared stateChanged signal.
    Q_PROPERTY(bool hasPlayback READ hasPlayback NOTIFY stateChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY stateChanged)
    Q_PROPERTY(QString title READ title NOTIFY stateChanged)
    Q_PROPERTY(QString trackUri READ trackUri NOTIFY stateChanged)   // to highlight the track in a list
    Q_PROPERTY(QString artists READ artists NOTIFY stateChanged)
    Q_PROPERTY(QString albumName READ albumName NOTIFY stateChanged)
    Q_PROPERTY(QUrl coverUrl READ coverUrl NOTIFY stateChanged)
    Q_PROPERTY(int durationMs READ durationMs NOTIFY stateChanged)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY stateChanged)
    Q_PROPERTY(int volume READ volume NOTIFY stateChanged)
    Q_PROPERTY(bool shuffle READ shuffle NOTIFY stateChanged)
    Q_PROPERTY(QString repeatMode READ repeatMode NOTIFY stateChanged)   // "off", "context", "track"   // -1 = the device does not allow volume changes
    // Progress changes several times a second: a separate signal, so not everything gets redrawn.
    Q_PROPERTY(int progressMs READ progressMs NOTIFY progressChanged)
    // Device list for QML: [{id, name, type, isActive}, …]
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)
    // true: a command (▶, play a playlist) is waiting for a device to appear (Spotify is starting in the background)
    Q_PROPERTY(bool waitingForDevice READ waitingForDevice NOTIFY waitingForDeviceChanged)

public:
    PlayerController(SpotifyApi &api, SpotifyAuth &auth, QObject *parent = nullptr);

    bool hasPlayback() const { return m_state.has_value(); }
    bool isPlaying() const { return m_state && m_state->isPlaying; }
    QString title() const { return track() ? track()->name : QString(); }
    QString trackUri() const { return track() ? track()->uri : QString(); }
    QString artists() const { return track() ? track()->artistNames() : QString(); }
    QString albumName() const { return track() ? track()->album.name : QString(); }
    QUrl coverUrl() const { return track() ? track()->album.imageUrl : QUrl(); }
    int durationMs() const { return track() ? track()->durationMs : 0; }
    QString deviceName() const { return m_state ? m_state->device.name : QString(); }
    // -1 if the volume is unknown or the device does not allow changing it (supports_volume: false)
    int volume() const
    {
        return (m_state && m_state->device.supportsVolume) ? m_state->device.volumePercent : -1;
    }
    bool shuffle() const { return m_state && m_state->shuffle; }
    QString repeatMode() const
    {
        return (m_state && !m_state->repeat.isEmpty()) ? m_state->repeat : QStringLiteral("off");
    }
    int progressMs() const;
    QVariantList devices() const;
    QString errorString() const { return m_errorString; }
    bool waitingForDevice() const { return bool(m_pendingCommand); }

    // Ask Spotify for the current state and the device list.
    Q_INVOKABLE void refresh();

    // "Our own" device is librespot on this computer. When it appears in the list and nothing
    // is playing anywhere, playback is moved to it (without starting the music).
    // If something is already playing on the phone, we do not take over: the user switches manually.
    void setPreferredDeviceName(const QString &name);

    // Commands
    Q_INVOKABLE void togglePlay();
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void seek(int positionMs);
    Q_INVOKABLE void setVolume(int percent);
    Q_INVOKABLE void transferTo(const QString &deviceId);
    Q_INVOKABLE void setShuffle(bool on);
    Q_INVOKABLE void toggleShuffle() { setShuffle(!shuffle()); }
    Q_INVOKABLE void setRepeatMode(const QString &mode);
    // Cycle repeat like Spotify does: off → playlist → track → off.
    Q_INVOKABLE void cycleRepeat();
    Q_INVOKABLE void seekBy(int deltaMs);   // seek relative to the current position (←/→)
    Q_INVOKABLE void changeVolumeBy(int delta);
    // Play a playlist (contextUri = "spotify:playlist:…") starting from track trackUri.
    Q_INVOKABLE void playContext(const QString &contextUri, const QString &trackUri);
    // Play a list of tracks starting at position index (for "Liked Songs").
    Q_INVOKABLE void playTracks(const QStringList &uris, int index);

signals:
    void stateChanged();
    void progressChanged();
    void devicesChanged();
    void errorStringChanged();
    void waitingForDeviceChanged();
    void trackChanged();   // the track changed (by id): useful for cover animations and notifications

private:
    const spotify::Track *track() const;
    void applyState(const std::optional<spotify::PlaybackState> &state);
    void refreshSoon();   // re-check the state shortly after a command
    void onCommandFinished(const spotify::ApiError &error);   // shared handler for command responses
    void setError(const QString &message);
    void onLoginStateChanged();
    void maybeTransferToPreferred();
    QString preferredDeviceId() const;   // id of "our own" device if it is in the list right now
    // Which device to send new music to: empty = the active one; otherwise "our own" or the first one.
    // false: there are no devices at all (the error has already been shown).
    bool pickTargetDevice(QString *deviceId);
    // No devices yet, but "our own" will appear soon (Spotify is starting in the background)?
    // Then remember the command and run it as soon as the device shows up in the list.
    bool deferUntilDevice(std::function<void()> command);
    void setPendingCommand(std::function<void()> command);

    SpotifyApi &m_api;
    SpotifyAuth &m_auth;

    std::optional<spotify::PlaybackState> m_state;   // empty = nothing is playing
    QList<spotify::Device> m_devices;
    QString m_errorString;
    QString m_preferredDeviceName;
    bool m_autoTransferDone = false;   // auto-transfer only once per session

    // Progress: m_state->progressMs is the value at the time of the last Spotify response,
    // m_progressClock is how much time has passed since. Current position = their sum (while playing).
    QElapsedTimer m_progressClock;

    QTimer m_pollTimer;       // Spotify polling
    QTimer m_progressTimer;   // progress redraw
    QTimer m_refreshSoonTimer;
    QTimer m_followUpTimer;   // second re-check one second after a command

    // Deferred command (see deferUntilDevice) and how long to wait for it before giving up.
    std::function<void()> m_pendingCommand;
    QTimer m_pendingTimeout;
};
