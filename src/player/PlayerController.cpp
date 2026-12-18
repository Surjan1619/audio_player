#include "PlayerController.h"

#include "spotify/SpotifyApi.h"
#include "spotify/SpotifyAuth.h"

#include <QVariantMap>

using spotify::ApiError;

namespace {
// How often to ask Spotify. Spotify does not publish its exact rate limit,
// but polling every 2–3 seconds for a single user is safe.
constexpr int kPollPlayingMs = 2000;   // while playing: more often, to notice track changes quickly
constexpr int kPollIdleMs = 5000;      // paused or nothing playing: less often
constexpr int kProgressTickMs = 250;   // smoothness of the progress bar (local, no network)
constexpr int kRefreshAfterCommandMs = 250;   // first re-check after a command (the request takes ~0.25 s)
constexpr int kFollowUpRefreshMs = 1000;      // second one, in case Spotify had not applied the command by the first
constexpr int kPendingPollMs = 1000;          // while a command waits for a device, ask every second
constexpr int kPendingTimeoutMs = 30000;      // the official Spotify usually starts in 3–10 s
}

PlayerController::PlayerController(SpotifyApi &api, SpotifyAuth &auth, QObject *parent)
    : QObject(parent)
    , m_api(api)
    , m_auth(auth)
{
    m_pollTimer.setInterval(kPollIdleMs);
    connect(&m_pollTimer, &QTimer::timeout, this, &PlayerController::refresh);

    m_progressTimer.setInterval(kProgressTickMs);
    connect(&m_progressTimer, &QTimer::timeout, this, [this] {
        emit progressChanged();
        // The track should have ended: do not wait for the next poll, ask right away.
        // The isActive check matters: otherwise every 250 ms we would restart the countdown,
        // and the request would never be sent.
        if (durationMs() > 0 && progressMs() >= durationMs() && !m_refreshSoonTimer.isActive())
            refreshSoon();
    });

    m_refreshSoonTimer.setSingleShot(true);
    m_refreshSoonTimer.setInterval(kRefreshAfterCommandMs);
    connect(&m_refreshSoonTimer, &QTimer::timeout, this, &PlayerController::refresh);

    m_followUpTimer.setSingleShot(true);
    m_followUpTimer.setInterval(kFollowUpRefreshMs);
    connect(&m_followUpTimer, &QTimer::timeout, this, &PlayerController::refresh);

    m_pendingTimeout.setSingleShot(true);
    m_pendingTimeout.setInterval(kPendingTimeoutMs);
    connect(&m_pendingTimeout, &QTimer::timeout, this, [this] {
        setPendingCommand({});
        setError(QStringLiteral("Spotify in the background did not show up as a device within 30 seconds. "
                                "Open Spotify manually or choose another device."));
    });

    connect(&m_auth, &SpotifyAuth::stateChanged, this, &PlayerController::onLoginStateChanged);
}

void PlayerController::onLoginStateChanged()
{
    if (m_auth.state() == SpotifyAuth::State::LoggedIn) {
        refresh();
        m_pollTimer.start();
    } else if (m_auth.state() == SpotifyAuth::State::LoggedOut) {
        m_pollTimer.stop();
        m_progressTimer.stop();
        setPendingCommand({});
        m_devices.clear();
        setError({});
        applyState(std::nullopt);
        emit devicesChanged();
    }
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
        applyState(state);
    });

    m_api.getDevices(this, [this](const QList<spotify::Device> &devices, const ApiError &error) {
        if (error.isError())
            return;   // the request above will show the error
        m_devices = devices;
        if (qEnvironmentVariableIsSet("AUDIO_PLAYER_DEBUG")) {
            QStringList names;
            for (const spotify::Device &d : devices)
                names << d.name + (d.isActive ? QStringLiteral(" (active)") : QString());
            qInfo().noquote() << "Devices:" << names.join(QStringLiteral(", "));
        }
        emit devicesChanged();
        // We were waiting for a device, and "our own" has appeared: run the deferred command
        // (it moves the music there itself, so the silent auto-transfer is no longer needed).
        if (m_pendingCommand && !preferredDeviceId().isEmpty()) {
            m_autoTransferDone = true;
            const auto command = m_pendingCommand;
            setPendingCommand({});
            command();
            return;
        }
        maybeTransferToPreferred();
    });
}

void PlayerController::setPreferredDeviceName(const QString &name)
{
    m_preferredDeviceName = name;
    m_autoTransferDone = false;
    refreshSoon();   // librespot has just started: see it in the list sooner
}

QString PlayerController::preferredDeviceId() const
{
    if (m_preferredDeviceName.isEmpty())
        return {};
    for (const spotify::Device &d : m_devices) {
        if (d.name == m_preferredDeviceName)
            return d.id;
    }
    return {};
}

void PlayerController::maybeTransferToPreferred()
{
    if (m_autoTransferDone)
        return;
    const QString id = preferredDeviceId();
    if (id.isEmpty())
        return;                    // librespot is not in the list yet: wait for the next poll
    m_autoTransferDone = true;
    if (isPlaying())
        return;                    // something is already playing (e.g. on the phone): do not take over
    // play = false: the device becomes active, but the music does not start by itself; wait for ▶.
    m_api.transferPlayback(id, /*play=*/false, this,
                           [this](const ApiError &e) { onCommandFinished(e); });
}

void PlayerController::applyState(const std::optional<spotify::PlaybackState> &state)
{
    const QString oldTrackId = track() ? track()->id : QString();

    m_state = state;
    m_progressClock.restart();   // the "time since the Spotify response" count starts from zero

    // Move the bar only while playing; adjust the polling rate to the situation.
    if (isPlaying())
        m_progressTimer.start();
    else
        m_progressTimer.stop();
    m_pollTimer.setInterval(m_pendingCommand ? kPendingPollMs
                                             : (isPlaying() ? kPollPlayingMs : kPollIdleMs));

    emit stateChanged();
    emit progressChanged();
    if ((track() ? track()->id : QString()) != oldTrackId)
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

QVariantList PlayerController::devices() const
{
    // QML does not know spotify::Device, but it does understand a list of "dictionaries" (QVariantMap):
    // in QML that is an array of JS objects whose fields are accessed as modelData.name.
    QVariantList list;
    for (const spotify::Device &d : m_devices) {
        list.append(QVariantMap{
            { "id", d.id },
            { "name", d.name },
            { "type", d.type },
            { "isActive", d.isActive },
        });
    }
    return list;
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
    // Nothing is playing anywhere (no active device): a plain play would get a 404.
    // If some device is available, move playback to it with play = true:
    // Spotify continues from where you stopped.
    // "Our own" device (librespot) first, if there is one; otherwise the first in the list.
    if (!m_state && m_devices.isEmpty() && deferUntilDevice([this] { play(); }))
        return;
    if (!m_state && !m_devices.isEmpty()) {
        const QString preferred = preferredDeviceId();
        transferTo(preferred.isEmpty() ? m_devices.first().id : preferred);
        return;
    }
    if (m_state) {   // optimistic: show "playing" right away
        m_state->progressMs = progressMs();
        m_state->isPlaying = true;
        applyState(m_state);
    }
    m_api.play(this, [this](const ApiError &e) { onCommandFinished(e); });
}

bool PlayerController::pickTargetDevice(QString *deviceId)
{
    deviceId->clear();
    if (m_state)
        return true;   // there is an active device: play there
    if (m_devices.isEmpty()) {
        if (!m_preferredDeviceName.isEmpty())
            return false;   // "our own" device is starting: the caller will defer the command
        setError(QStringLiteral("No Spotify Connect devices: wait until Spotify starts "
                                "in the background, or open Spotify on your phone."));
        return false;
    }
    const QString preferred = preferredDeviceId();
    *deviceId = preferred.isEmpty() ? m_devices.first().id : preferred;
    return true;
}

void PlayerController::playContext(const QString &contextUri, const QString &trackUri)
{
    QString deviceId;
    if (!pickTargetDevice(&deviceId)) {
        deferUntilDevice([=, this] { playContext(contextUri, trackUri); });
        return;
    }
    m_api.playContext(contextUri, trackUri, deviceId, this,
                      [this](const ApiError &e) { onCommandFinished(e); });
}

void PlayerController::playTracks(const QStringList &uris, int index)
{
    QString deviceId;
    if (uris.isEmpty())
        return;
    if (!pickTargetDevice(&deviceId)) {
        deferUntilDevice([=, this] { playTracks(uris, index); });
        return;
    }
    // Spotify accepts a limited list at once: take a window around the selected track.
    constexpr int kWindow = 100;
    const int start = qBound(0, index - kWindow / 2, qMax(0, int(uris.size()) - kWindow));
    m_api.playUris(uris.mid(start, kWindow), index - start, deviceId, this,
                   [this](const ApiError &e) { onCommandFinished(e); });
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
    m_api.setVolume(percent, this, [this](const ApiError &e) { onCommandFinished(e); });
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
        setError(QStringLiteral("No active device: start Spotify on your phone or "
                                "computer, or choose a device in the list."));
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

bool PlayerController::deferUntilDevice(std::function<void()> command)
{
    // Defer only if "our own" device is really expected (Spotify is starting in the
    // background). Otherwise there is nothing to wait for: let the command show the usual error.
    if (m_preferredDeviceName.isEmpty() || !m_devices.isEmpty())
        return false;
    setError({});
    setPendingCommand(std::move(command));
    return true;
}

void PlayerController::setPendingCommand(std::function<void()> command)
{
    const bool wasWaiting = bool(m_pendingCommand);
    m_pendingCommand = std::move(command);
    if (m_pendingCommand) {
        m_pendingTimeout.start();                 // a repeated command extends the wait
        m_pollTimer.setInterval(kPendingPollMs);  // ask more often to notice the device sooner
        refreshSoon();
    } else {
        m_pendingTimeout.stop();
        m_pollTimer.setInterval(isPlaying() ? kPollPlayingMs : kPollIdleMs);
    }
    if (wasWaiting != bool(m_pendingCommand))
        emit waitingForDeviceChanged();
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
