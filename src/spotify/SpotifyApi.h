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

    // --- Библиотека (этап 6) ---
    // Списки приходят страницами. Первый вызов — с пустым nextUrl; чтобы получить следующую
    // страницу, передайте page.next из предыдущего ответа.

    // GET /me/playlists — ваши плейлисты (созданные и сохранённые)
    void getMyPlaylists(const QString &nextUrl, QObject *context,
                        Callback<spotify::Page<spotify::Playlist>> done);
    // GET /playlists/{id}/items — треки плейлиста. Если сервер не знает /items (старый API),
    // сам повторяет запрос по старому адресу /tracks.
    void getPlaylistTracks(const QString &playlistId, const QString &nextUrl, QObject *context,
                           Callback<spotify::Page<spotify::Track>> done);
    // GET /me/tracks — «Любимые треки»
    void getSavedTracks(const QString &nextUrl, QObject *context,
                        Callback<spotify::Page<spotify::Track>> done);

    // GET /albums/{id}/tracks — треки альбома (album нужен, чтобы подставить обложку в треки)
    void getAlbumTracks(const spotify::Album &album, const QString &nextUrl, QObject *context,
                        Callback<spotify::Page<spotify::Track>> done);

    // GET /search — поиск треков, исполнителей, альбомов и плейлистов сразу.
    // limit — сколько штук каждого типа (для приложений в режиме разработки Spotify
    // разрешает не больше 10).
    void search(const QString &query, int limit, QObject *context,
                Callback<spotify::SearchResults> done);

    // --- Команды воспроизведения (нужен Premium) ---
    // Ответ на команду — только «получилось или нет», поэтому callback принимает одну ошибку.
    // Частые ошибки: 404 «No active device» (нигде не открыт Spotify),
    //                403 «Restriction violated» (например, «назад» на первом треке).
    using DoneCallback = std::function<void(const spotify::ApiError &error)>;

    void play(QObject *context, DoneCallback done);                    // PUT  /me/player/play
    // PUT /me/player/play с телом: играть плейлист/альбом (contextUri) начиная с трека offsetUri.
    // deviceId — на каком устройстве (пусто = на активном).
    void playContext(const QString &contextUri, const QString &offsetUri, const QString &deviceId,
                     QObject *context, DoneCallback done);
    // То же, но списком треков (для «Любимых треков» — у них нет context_uri).
    void playUris(const QStringList &uris, int offset, const QString &deviceId,
                  QObject *context, DoneCallback done);
    void pause(QObject *context, DoneCallback done);                   // PUT  /me/player/pause
    void next(QObject *context, DoneCallback done);                    // POST /me/player/next
    void previous(QObject *context, DoneCallback done);                // POST /me/player/previous
    void seek(int positionMs, QObject *context, DoneCallback done);    // PUT  /me/player/seek
    void setVolume(int percent, QObject *context, DoneCallback done);  // PUT  /me/player/volume
    void setShuffle(bool on, QObject *context, DoneCallback done);     // PUT  /me/player/shuffle
    // mode: "off", "context" (повторять плейлист/альбом) или "track" (повторять трек)
    void setRepeat(const QString &mode, QObject *context, DoneCallback done);  // PUT /me/player/repeat
    // PUT /me/player — перенести воспроизведение на другое устройство Spotify Connect
    void transferPlayback(const QString &deviceId, bool play, QObject *context, DoneCallback done);

    // Низкоуровневый запрос — на нём построены методы выше.
    // path — относительно https://api.spotify.com/v1, например "/me/player/next",
    // или полный адрес, начинающийся с https://api.spotify.com/v1 (так приходит page.next).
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
