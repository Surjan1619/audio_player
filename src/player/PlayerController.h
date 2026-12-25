#pragma once

#include "spotify/Models.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QUrl>

#include <optional>

class SpotifyApi;
class SpotifyAuth;
namespace spotify { struct ApiError; }   // declared in SpotifyApi.h; a forward declaration is enough here

// The player "remote": what the UI works with (the island, the tray and MPRIS).
//
// What it does:
//   • every few seconds asks Spotify what is playing (the Web API does not push events);
//     how often depends on whether anyone is looking, see setAttention();
//   • between polls counts the track progress itself, and asks again when the track should end;
//   • runs commands: play/pause, next/previous, seeking, volume, switching devices.
//
// Commands are "optimistic": the UI changes immediately (e.g. ⏸ → ▶), and half a second later
// we re-check the real state with Spotify. That makes the buttons feel instant.
class PlayerController : public QObject
{
    Q_OBJECT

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
    const QList<spotify::Device> &devices() const { return m_devices; }
    const QList<spotify::Track> &queue() const { return m_queue; }
    // Is the current track in "Liked Songs"? Empty: not known.
    std::optional<bool> liked() const { return m_liked; }
    QString errorString() const { return m_errorString; }

    // How closely the user is looking. Every poll is a network request that wakes the computer
    // up, and Spotify limits their number, so the less is visible, the less often we ask.
    enum class Attention {
        Hidden,    // a thin line: only the tray and the GNOME menu show the track
        Glance,    // the compact capsule
        Focused,   // the mini player is open
    };
    void setAttention(Attention attention);

    void refresh();          // ask Spotify what is playing
    void refreshDevices();   // the device list: only when it is needed
    void refreshQueue();     // likewise
    void refreshSoon();      // ask again in a moment (something has probably changed)

    // Commands
    void togglePlay();
    void play();
    void pause();
    void next();
    void previous();
    void seek(int positionMs);
    void setVolume(int percent);
    void transferTo(const QString &deviceId);
    void setShuffle(bool on);
    void toggleShuffle() { setShuffle(!shuffle()); }
    void setRepeatMode(const QString &mode);
    // Cycle repeat like Spotify does: off → playlist → track → off.
    void cycleRepeat();
    void seekBy(int deltaMs);   // seek relative to the current position (←/→)
    void changeVolumeBy(int delta);
    void toggleLike();

    // Sleep timer: pause after some minutes, or when the current track ends.
    static constexpr int kSleepAtTrackEnd = -1;
    void setSleep(int minutes);   // 0: off
    int sleepMode() const { return m_sleepMode; }
    QDateTime sleepAt() const { return m_sleepAt; }

signals:
    void stateChanged();
    void devicesChanged();
    void errorStringChanged();
    void trackChanged();   // by id

private:
    const spotify::Track *track() const;
    void applyState(const std::optional<spotify::PlaybackState> &state);
    void updatePolling();
    void updateLiked();
    void armSleepAtTrackEnd();
    void fallAsleep();
    void onCommandFinished(const spotify::ApiError &error);   // shared handler for command responses
    void setError(const QString &message);
    void onLoginStateChanged();

    SpotifyApi &m_api;
    SpotifyAuth &m_auth;

    std::optional<spotify::PlaybackState> m_state;   // empty = nothing is playing
    QList<spotify::Device> m_devices;
    QList<spotify::Track> m_queue;
    std::optional<bool> m_liked;
    QString m_likedUri;   // the track m_liked is about (or is being asked about)
    int m_sleepMode = 0;
    QDateTime m_sleepAt;
    QTimer m_sleepTimer;
    QString m_errorString;
    Attention m_attention = Attention::Glance;

    // Progress: m_state->progressMs is the value at the time of the last Spotify response,
    // m_progressClock is how much time has passed since. Current position = their sum (while playing).
    QElapsedTimer m_progressClock;

    QTimer m_pollTimer;       // Spotify polling
    QTimer m_trackEndTimer;   // fires when the track should have ended
    QTimer m_refreshSoonTimer;
    QTimer m_followUpTimer;   // second re-check one second after a command
    QTimer m_volumeTimer;     // a turn of the wheel is many steps: send only the last value
};
