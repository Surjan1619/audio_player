#include "PlayerController.h"

#include "spotify/SpotifyApi.h"
#include "spotify/SpotifyAuth.h"

using spotify::ApiError;

PlayerController::PlayerController(SpotifyApi &api, SpotifyAuth &auth, QObject *parent)
    : QObject(parent)
    , m_api(api)
    , m_auth(auth)
{
    // Как только вошли — сразу узнать, что играет. При выходе — всё очистить.
    connect(&m_auth, &SpotifyAuth::stateChanged, this, [this] {
        if (m_auth.state() == SpotifyAuth::State::LoggedIn) {
            refresh();
        } else if (m_auth.state() == SpotifyAuth::State::LoggedOut) {
            m_state.reset();
            m_devices.clear();
            setError({});
            emit stateChanged();
            emit devicesChanged();
        }
    });
}

void PlayerController::refresh()
{
    if (m_auth.state() != SpotifyAuth::State::LoggedIn)
        return;

    // Два независимых запроса уходят одновременно; ответы придут в любом порядке.
    // `this` как context: если PlayerController удалят раньше ответа, лямбда не вызовется.
    m_api.getPlaybackState(this, [this](const std::optional<spotify::PlaybackState> &state,
                                        const ApiError &error) {
        if (error.isError()) {
            setError(QStringLiteral("Не удалось получить состояние: %1").arg(error.message));
            return;
        }
        setError({});
        m_state = state;
        emit stateChanged();
    });

    m_api.getDevices(this, [this](const QList<spotify::Device> &devices, const ApiError &error) {
        if (error.isError())
            return;   // ошибку уже покажет запрос выше, второй раз не дублируем
        m_devices = devices;
        emit devicesChanged();
    });
}

QStringList PlayerController::deviceNames() const
{
    QStringList names;
    for (const spotify::Device &d : m_devices)
        names.append(d.isActive ? d.name + QStringLiteral(" ▶") : d.name);
    return names;
}

const spotify::Track *PlayerController::track() const
{
    // optional внутри optional: сначала «есть ли воспроизведение», потом «трек ли это».
    if (m_state && m_state->track)
        return &*m_state->track;
    return nullptr;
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
