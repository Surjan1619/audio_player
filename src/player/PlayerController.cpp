#include "PlayerController.h"

#include "spotify/SpotifyApi.h"
#include "spotify/SpotifyAuth.h"

#include <QVariantMap>

using spotify::ApiError;

namespace {
// Как часто спрашивать Spotify. Лимит запросов у Spotify не опубликован точно,
// но опрос раз в 2–3 секунды для одного пользователя безопасен.
constexpr int kPollPlayingMs = 2000;   // когда играет — чаще, чтобы быстро заметить смену трека
constexpr int kPollIdleMs = 5000;      // на паузе или когда ничего не играет — реже
constexpr int kProgressTickMs = 250;   // плавность полоски прогресса (это локально, без сети)
constexpr int kRefreshAfterCommandMs = 250;   // первая перепроверка после команды (запрос ~0.25 с)
constexpr int kFollowUpRefreshMs = 1000;      // вторая — если Spotify не успел применить команду к первой
constexpr int kPendingPollMs = 1000;          // пока команда ждёт устройство — спрашиваем каждую секунду
constexpr int kPendingTimeoutMs = 30000;      // официальный Spotify обычно запускается за 3–10 с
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
        // Трек должен был закончиться — не ждём очередного опроса, спрашиваем сразу.
        // Проверка isActive важна: иначе каждые 250 мс мы бы перезапускали отсчёт,
        // и запрос не ушёл бы никогда.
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
        setError(QStringLiteral("Spotify в фоне так и не появился как устройство за 30 секунд. "
                                "Откройте Spotify вручную или выберите другое устройство."));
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

// ---------------- Чтение состояния ----------------

void PlayerController::refresh()
{
    if (m_auth.state() != SpotifyAuth::State::LoggedIn)
        return;

    m_api.getPlaybackState(this, [this](const std::optional<spotify::PlaybackState> &state,
                                        const ApiError &error) {
        if (error.isError()) {
            setError(QStringLiteral("Не удалось получить состояние: %1").arg(error.message));
            return;
        }
        applyState(state);
    });

    m_api.getDevices(this, [this](const QList<spotify::Device> &devices, const ApiError &error) {
        if (error.isError())
            return;   // ошибку уже покажет запрос выше
        m_devices = devices;
        if (qEnvironmentVariableIsSet("AUDIO_PLAYER_DEBUG")) {
            QStringList names;
            for (const spotify::Device &d : devices)
                names << d.name + (d.isActive ? QStringLiteral(" (активно)") : QString());
            qInfo().noquote() << "Устройства:" << names.join(QStringLiteral(", "));
        }
        emit devicesChanged();
        // Ждали устройство, и «своё» появилось — выполняем отложенную команду
        // (она сама перенесёт музыку туда, поэтому автоперенос без звука уже не нужен).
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
    refreshSoon();   // librespot только что запустился — быстрее увидеть его в списке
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
        return;                    // librespot ещё не появился в списке — подождём следующего опроса
    m_autoTransferDone = true;
    if (isPlaying())
        return;                    // что-то уже играет (например, на телефоне) — не перехватываем
    // play = false: устройство станет активным, но музыка не заиграет сама — ждём ▶.
    m_api.transferPlayback(id, /*play=*/false, this,
                           [this](const ApiError &e) { onCommandFinished(e); });
}

void PlayerController::applyState(const std::optional<spotify::PlaybackState> &state)
{
    const QString oldTrackId = track() ? track()->id : QString();

    m_state = state;
    m_progressClock.restart();   // отсчёт «сколько прошло с ответа Spotify» — с нуля

    // Полоску двигаем, только пока играет; частоту опроса подстраиваем под ситуацию.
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
    // QML не знает про spotify::Device, а вот список «словарей» (QVariantMap) понимает:
    // в QML это массив JS-объектов, к полям можно обращаться как modelData.name.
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
    // optional внутри optional: сначала «есть ли воспроизведение», потом «трек ли это».
    if (m_state && m_state->track)
        return &*m_state->track;
    return nullptr;
}

// ---------------- Команды ----------------

void PlayerController::togglePlay()
{
    isPlaying() ? pause() : play();
}

void PlayerController::play()
{
    // Нигде не играет (нет активного устройства) — обычный play получил бы 404.
    // Если какое-то устройство доступно, переносим воспроизведение на него с play = true:
    // Spotify продолжит с того места, где вы остановились.
    // Сначала — «своё» устройство (librespot), если оно есть; иначе — первое в списке.
    if (!m_state && m_devices.isEmpty() && deferUntilDevice([this] { play(); }))
        return;
    if (!m_state && !m_devices.isEmpty()) {
        const QString preferred = preferredDeviceId();
        transferTo(preferred.isEmpty() ? m_devices.first().id : preferred);
        return;
    }
    if (m_state) {   // оптимистично: сразу показываем «играет»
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
        return true;   // есть активное устройство — играем там
    if (m_devices.isEmpty()) {
        if (!m_preferredDeviceName.isEmpty())
            return false;   // «своё» устройство запускается — вызывающий отложит команду
        setError(QStringLiteral("Нет устройств Spotify Connect: подождите, пока запустится "
                                "Spotify в фоне, или откройте Spotify на телефоне."));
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
    // Spotify принимает за раз ограниченный список: берём окно вокруг выбранного трека.
    constexpr int kWindow = 100;
    const int start = qBound(0, index - kWindow / 2, qMax(0, int(uris.size()) - kWindow));
    m_api.playUris(uris.mid(start, kWindow), index - start, deviceId, this,
                   [this](const ApiError &e) { onCommandFinished(e); });
}

void PlayerController::pause()
{
    if (m_state) {
        m_state->progressMs = progressMs();   // запомнить, где остановились
        m_state->isPlaying = false;
        applyState(m_state);
    }
    m_api.pause(this, [this](const ApiError &e) { onCommandFinished(e); });
}

void PlayerController::next()
{
    // Оптимистично: новый трек начнётся с начала — сразу обнуляем полоску.
    // Название узнаем только из ответа Spotify (через ~0.25 с).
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
        return;   // устройство не даёт менять громкость — не шлём заведомо неудачную команду
    m_state->device.volumePercent = qBound(0, percent, 100);
    emit stateChanged();
    m_api.setVolume(percent, this, [this](const ApiError &e) { onCommandFinished(e); });
}

void PlayerController::setShuffle(bool on)
{
    if (!m_state)
        return;   // нечего перемешивать — нигде не играет
    m_state->shuffle = on;   // оптимистично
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
        setError(QStringLiteral("Нет активного устройства: включите Spotify на телефоне или "
                                "компьютере, или выберите устройство в списке."));
    } else if (error.httpStatus == 403) {
        // Например, «назад» на первом треке или команда без Premium.
        setError(QStringLiteral("Spotify не разрешил команду: %1").arg(error.message));
    } else {
        setError(error.message);
    }
    // В любом случае — перепроверить настоящее состояние (и откатить оптимистичное, если не вышло).
    // Дважды: быстро (обычно Spotify уже успел) и через секунду — на случай, если не успел.
    refreshSoon();
    m_followUpTimer.start();
}

bool PlayerController::deferUntilDevice(std::function<void()> command)
{
    // Откладываем, только если «своё» устройство действительно ожидается (Spotify в фоне
    // запускается). Иначе ждать нечего — пусть команда покажет обычную ошибку.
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
        m_pendingTimeout.start();                 // повторная команда продлевает ожидание
        m_pollTimer.setInterval(kPendingPollMs);  // чаще спрашиваем — быстрее заметим устройство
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
    m_refreshSoonTimer.start();   // повторный start() просто перезапускает отсчёт — запросы не копятся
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
