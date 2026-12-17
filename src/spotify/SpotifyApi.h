#pragma once

#include "Models.h"

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>
#include <optional>

class QNetworkAccessManager;
class SpotifyAuth;

namespace spotify {

// Ошибка запроса. httpStatus == 0 и пустое message — ошибки нет.
struct ApiError {
    int httpStatus = 0;   // 401, 404, 429, … или 0, если сеть недоступна
    QString message;

    bool isError() const { return httpStatus != 0 || !message.isEmpty(); }
};

} // namespace spotify

// Клиент Spotify Web API: отправляет HTTP-запросы на https://api.spotify.com/v1/…
// и превращает JSON-ответы в структуры из Models.h.
//
// Все методы асинхронные: они сразу возвращаются, а результат приходит в callback
// (функцию, которую ты передал), когда сервер ответит. Аргумент `context` (обязательный) —
// объект-получатель: если он успеет удалиться до ответа, callback не вызовется
// (так не будет обращения к уже удалённому объекту).
//
// Что класс делает сам, чтобы вызывающему коду было просто:
//   401 Unauthorized  → просит SpotifyAuth обновить токен и повторяет запрос один раз;
//   429 Too Many Requests → ждёт столько секунд, сколько сказал сервер (Retry-After), и повторяет;
//   204 No Content    → это не ошибка: например, «сейчас ничего не играет».
class SpotifyApi : public QObject
{
    Q_OBJECT

public:
    template <typename T>
    using Callback = std::function<void(const T &result, const spotify::ApiError &error)>;

    explicit SpotifyApi(SpotifyAuth &auth, QObject *parent = nullptr);

    // GET /v1/me — профиль пользователя
    void getProfile(QObject *context, Callback<spotify::UserProfile> done);

    // GET /v1/me/player — что играет. Пустой optional = нет активного воспроизведения.
    void getPlaybackState(QObject *context, Callback<std::optional<spotify::PlaybackState>> done);

    // GET /v1/me/player/devices — список устройств Spotify Connect
    void getDevices(QObject *context, Callback<QList<spotify::Device>> done);

    // Низкоуровневый запрос — на нём построены методы выше, пригодится на этапе 5 (PUT/POST).
    // path — относительно https://api.spotify.com/v1, например "/me/player/next".
    // В done приходят: тело ответа (может быть пустым при 204) и ошибка.
    using RawCallback = std::function<void(const QByteArray &body, const spotify::ApiError &error)>;
    void request(const QByteArray &verb, const QString &path, const QByteArray &body,
                 QObject *context, RawCallback done);

private:
    void send(const QByteArray &verb, const QString &path, const QByteArray &body,
              QPointer<QObject> context, RawCallback done, int attempt);

    SpotifyAuth &m_auth;
    QNetworkAccessManager *m_network = nullptr;
};
