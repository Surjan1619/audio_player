#include "PlayerController.h"

#include "spotify/SpotifyApi.h"
#include "spotify/SpotifyAuth.h"

#include <utility>

using spotify::ApiError;

namespace {
// How often to ask Spotify, by attention: hidden, glance, focused. Track changes are usually
// noticed sooner: when the track ends (m_trackEndTimer), after our own commands, on hover, and
// when the Spotify app on this computer reports a change (MprisService).
constexpr int kPollPlayingMs[] = { 20000, 5000, 3000 };
constexpr int kPollIdleMs[] = { 30000, 10000, 5000 };
constexpr int kRefreshAfterCommandMs = 250;   // first re-check after a command (the request takes ~0.25 s)
constexpr int kFollowUpRefreshMs = 1000;      // second one, in case Spotify had not applied the command by the first
constexpr int kAfterTrackEndMs = 400;         // give Spotify a moment to start the next track
constexpr int kVolumeDelayMs = 200;
constexpr int kBeforeTrackEndMs = 900;        // "stop at the end of the track": when to send the pause
constexpr int kQueueLength = 5;               // how many next tracks to show
}

PlayerController::PlayerController(SpotifyApi &api, SpotifyAuth &auth, QObject *parent)
    : QObject(parent)
    , m_api(api)
    , m_auth(auth)
{
    // Coarse: the system may group our wake-ups with others, which saves power.
    m_pollTimer.setTimerType(Qt::VeryCoarseTimer);
    connect(&m_pollTimer, &QTimer::timeout, this, &PlayerController::refresh);

    const auto setUp = [this](QTimer &timer, int ms, auto slot) {
        timer.setSingleShot(true);
        timer.setInterval(ms);
        connect(&timer, &QTimer::timeout, this, slot);
    };
    setUp(m_refreshSoonTimer, kRefreshAfterCommandMs, &PlayerController::refresh);
    setUp(m_followUpTimer, kFollowUpRefreshMs, &PlayerController::refresh);
    setUp(m_trackEndTimer, 0, &PlayerController::refresh);
    setUp(m_sleepTimer, 0, &PlayerController::fallAsleep);
    setUp(m_volumeTimer, kVolumeDelayMs, [this] {
        if (volume() >= 0)
            m_api.setVolume(volume(), this, [this](const ApiError &e) { onCommandFinished(e); });
    });

    connect(&m_auth, &SpotifyAuth::stateChanged, this, &PlayerController::onLoginStateChanged);
}

void PlayerController::onLoginStateChanged()
{
    if (m_auth.state() == SpotifyAuth::State::LoggedIn) {
        refresh();
        updatePolling();
        m_pollTimer.start();
    } else if (m_auth.state() == SpotifyAuth::State::LoggedOut) {
        for (QTimer *t : { &m_pollTimer, &m_trackEndTimer, &m_refreshSoonTimer, &m_followUpTimer, &m_volumeTimer })
            t->stop();
        m_devices.clear();
        m_queue.clear();
        setSleep(0);
        setError({});
        applyState(std::nullopt);
    }
}

void PlayerController::setAttention(Attention attention)
{
    if (m_attention == attention)
        return;
    const bool closer = attention > m_attention;
    m_attention = attention;
    updatePolling();
    if (closer) {
        refreshSoon();   // what we know may be up to half a minute old
        updateLiked();
    }
}

void PlayerController::updatePolling()
{
    const int interval = (isPlaying() ? kPollPlayingMs : kPollIdleMs)[int(m_attention)];
    if (m_pollTimer.interval() != interval)
        m_pollTimer.setInterval(interval);   // restarts the countdown, so only on a real change
}

// ---------------- Reading the state ----------------

void PlayerController::refresh()
{
    if (m_auth.state() != SpotifyAuth::State::LoggedIn)
        return;

    m_api.getPlaybackState(this, [this](const std::optional<spotify::PlaybackState> &state,
                                        const ApiError &error) {
        if (error.isError()) {
            setError(QStringLiteral("Could not get the playback state: %1").arg(error.message));
            return;
        }
        // A volume change is still waiting to be sent: do not jump back to the old value.
        if (state && m_volumeTimer.isActive() && volume() >= 0) {
            auto updated = state;
            updated->device.volumePercent = volume();
            applyState(updated);
            return;
        }
        applyState(state);
    });
}

void PlayerController::refreshDevices()
{
    if (m_auth.state() != SpotifyAuth::State::LoggedIn)
        return;
    m_api.getDevices(this, [this](const QList<spotify::Device> &devices, const ApiError &error) {
        if (error.isError()) {
            setError(error.message);
            return;
        }
        m_devices = devices;
        emit devicesChanged();
    });
}

void PlayerController::refreshQueue()
{
    if (m_auth.state() != SpotifyAuth::State::LoggedIn)
        return;
    m_api.getQueue(this, [this](const QList<spotify::Track> &tracks, const ApiError &error) {
        if (error.isError()) {
            setError(error.message);
            return;
        }
        m_queue = tracks.first(qMin<qsizetype>(tracks.size(), kQueueLength));
        emit stateChanged();
    });
}

void PlayerController::updateLiked()
{
    // Once per track, and not while nobody can see the heart.
    const QString uri = trackUri();
    if (uri == m_likedUri || m_attention == Attention::Hidden)
        return;
    m_likedUri = uri;
    m_liked.reset();
    if (uri.isEmpty())
        return;
    m_api.isSaved(uri, this, [this, uri](bool saved, const ApiError &error) {
        if (error.isError() || uri != m_likedUri)
            return;   // no heart then: not worth bothering the user with an error
        m_liked = saved;
        emit stateChanged();
    });
}

void PlayerController::toggleLike()
{
    if (!m_liked || m_likedUri != trackUri())
        return;
    const QString uri = m_likedUri;
    const bool saved = !*m_liked;
    m_liked = saved;   // optimistic
    emit stateChanged();
    m_api.setSaved(uri, saved, this, [this, uri, saved](const ApiError &error) {
        if (!error.isError())
            return;
        if (uri == m_likedUri)
            m_liked = !saved;
        // Logins from before the heart existed do not include this permission.
        setError(error.httpStatus == 403 ? QStringLiteral("To use the heart, log out and in again (tray menu)")
                                         : error.message);
        emit stateChanged();
    });
}

// ---------------- Sleep timer ----------------

void PlayerController::setSleep(int minutes)
{
    m_sleepMode = minutes;
    m_sleepAt = {};
    m_sleepTimer.stop();
    if (minutes > 0) {
        m_sleepAt = QDateTime::currentDateTime().addSecs(minutes * 60);
        m_sleepTimer.start(minutes * 60 * 1000);
    } else if (minutes == kSleepAtTrackEnd) {
        armSleepAtTrackEnd();
    }
    emit stateChanged();
}

void PlayerController::armSleepAtTrackEnd()
{
    // A bit early: the command needs time to get there, and the next track must not start.
    if (isPlaying() && durationMs() > 0)
        m_sleepTimer.start(qMax(0, durationMs() - progressMs() - kBeforeTrackEndMs));
    else
        m_sleepTimer.stop();   // paused: armed again when the music continues
}

void PlayerController::fallAsleep()
{
    m_sleepMode = 0;
    m_sleepAt = {};
    if (isPlaying())
        pause();
    else
        emit stateChanged();
}

void PlayerController::applyState(const std::optional<spotify::PlaybackState> &state)
{
    const QString oldTrackId = track() ? track()->id : QString();

    m_state = state;
    m_progressClock.restart();   // the "time since the Spotify response" count starts from zero

    updatePolling();

    // Look again right when the track should end, instead of polling often to notice it.
    if (isPlaying() && durationMs() > 0)
        m_trackEndTimer.start(qMax(0, durationMs() - progressMs()) + kAfterTrackEndMs);
    else
        m_trackEndTimer.stop();

    const bool changed = (track() ? track()->id : QString()) != oldTrackId;
    if (m_sleepMode == kSleepAtTrackEnd) {
        if (changed && !oldTrackId.isEmpty())
            QTimer::singleShot(0, this, &PlayerController::fallAsleep);   // skipped or missed the end
        else
            armSleepAtTrackEnd();
    }
    updateLiked();
    emit stateChanged();
    if (changed)
        emit trackChanged();
}

int PlayerController::progressMs() const
{
    if (!m_state)
        return 0;
    qint64 ms = m_state->progressMs;
    if (m_state->isPlaying && m_progressClock.isValid())
        ms += m_progressClock.elapsed();
    const int duration = durationMs();
    return int(duration > 0 ? qMin<qint64>(ms, duration) : ms);
}

const spotify::Track *PlayerController::track() const
{
    // optional inside optional: first "is there playback", then "is it a track".
    if (m_state && m_state->track)
        return &*m_state->track;
    return nullptr;
}

// ---------------- Commands ----------------

void PlayerController::togglePlay()
{
    isPlaying() ? pause() : play();
}

void PlayerController::play()
{
    // Nothing is playing anywhere (no active device): a plain play would get a 404. So find a
    // device and move playback to it: Spotify continues from where you stopped.
    if (!m_state) {
        m_api.getDevices(this, [this](const QList<spotify::Device> &devices, const ApiError &error) {
            if (error.isError()) {
                setError(error.message);
                return;
            }
            m_devices = devices;
            emit devicesChanged();
            if (devices.isEmpty())
                setError(QStringLiteral("No device: open Spotify on your phone or computer"));
            else
                transferTo(devices.first().id);
        });
        return;
    }
    m_state->progressMs = progressMs();   // optimistic: show "playing" right away
    m_state->isPlaying = true;
    applyState(m_state);
    m_api.play(this, [this](const ApiError &e) { onCommandFinished(e); });
}

void PlayerController::pause()
{
    if (m_state) {
        m_state->progressMs = progressMs();   // remember where we stopped
        m_state->isPlaying = false;
        applyState(m_state);
    }
    m_api.pause(this, [this](const ApiError &e) { onCommandFinished(e); });
}

void PlayerController::next()
{
    // Optimistic: the new track starts from the beginning, so reset the bar right away.
    // We learn the title only from the Spotify response (in ~0.25 s).
    if (m_state) {
        m_state->progressMs = 0;
        applyState(m_state);
    }
    m_api.next(this, [this](const ApiError &e) { onCommandFinished(e); });
}

void PlayerController::previous()
{
    m_api.previous(this, [this](const ApiError &e) { onCommandFinished(e); });
}

void PlayerController::seek(int positionMs)
{
    if (m_state) {
        m_state->progressMs = positionMs;
        applyState(m_state);
    }
    m_api.seek(positionMs, this, [this](const ApiError &e) { onCommandFinished(e); });
}

void PlayerController::setVolume(int percent)
{
    if (volume() < 0)
        return;   // the device does not allow volume changes: do not send a command that is bound to fail
    m_state->device.volumePercent = qBound(0, percent, 100);
    emit stateChanged();
    m_volumeTimer.start();   // sent a moment later, once the value settles
}

void PlayerController::setShuffle(bool on)
{
    if (!m_state)
        return;   // nothing to shuffle: nothing is playing anywhere
    m_state->shuffle = on;   // optimistic
    emit stateChanged();
    m_api.setShuffle(on, this, [this](const ApiError &e) { onCommandFinished(e); });
}

void PlayerController::setRepeatMode(const QString &mode)
{
    if (!m_state)
        return;
    m_state->repeat = mode;
    emit stateChanged();
    m_api.setRepeat(mode, this, [this](const ApiError &e) { onCommandFinished(e); });
}

void PlayerController::cycleRepeat()
{
    const QString mode = repeatMode();
    setRepeatMode(mode == QLatin1String("off")       ? QStringLiteral("context")
                  : mode == QLatin1String("context") ? QStringLiteral("track")
                                                     : QStringLiteral("off"));
}

void PlayerController::seekBy(int deltaMs)
{
    if (!m_state || durationMs() <= 0)
        return;
    seek(qBound(0, progressMs() + deltaMs, durationMs() - 1000));
}

void PlayerController::changeVolumeBy(int delta)
{
    if (volume() >= 0)
        setVolume(volume() + delta);
}

void PlayerController::transferTo(const QString &deviceId)
{
    m_api.transferPlayback(deviceId, /*play=*/true, this,
                           [this](const ApiError &e) { onCommandFinished(e); });
}

void PlayerController::onCommandFinished(const ApiError &error)
{
    if (!error.isError()) {
        setError({});
    } else if (error.httpStatus == 404) {
        setError(QStringLiteral("No device: open Spotify on your phone or computer"));
    } else if (error.httpStatus == 403) {
        // For example, "previous" on the first track or a command without Premium.
        setError(QStringLiteral("Spotify did not allow the command: %1").arg(error.message));
    } else {
        setError(error.message);
    }
    // In any case, re-check the real state (and roll back the optimistic one if it failed).
    // Twice: quickly (Spotify has usually applied it by then) and after a second, in case it had not.
    refreshSoon();
    m_followUpTimer.start();
}

void PlayerController::refreshSoon()
{
    m_refreshSoonTimer.start();   // calling start() again just restarts the countdown, requests do not pile up
}

void PlayerController::setError(const QString &message)
{
    if (m_errorString == message)
        return;
    if (!message.isEmpty())
        qWarning().noquote() << "PlayerController:" << message;
    m_errorString = message;
    emit errorStringChanged();
}
