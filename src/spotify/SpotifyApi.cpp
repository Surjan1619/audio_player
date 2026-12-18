#include "SpotifyApi.h"

#include "SpotifyAuth.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

using spotify::ApiError;

namespace {
const QString kBaseUrl = QStringLiteral("https://api.spotify.com/v1");
constexpr int kMaxAttempts = 3;   // the first attempt + up to two retries (401/429)

// Spotify sends errors like this: {"error": {"status": 404, "message": "No active device found"}}
QString errorMessageFrom(const QByteArray &body)
{
    const QJsonObject error = QJsonDocument::fromJson(body).object().value("error").toObject();
    return error.value("message").toString();
}

QJsonObject jsonObject(const QByteArray &body)
{
    return QJsonDocument::fromJson(body).object();
}
}

SpotifyApi::SpotifyApi(SpotifyAuth &auth, QObject *parent)
    : QObject(parent)
    , m_auth(auth)
    , m_network(new QNetworkAccessManager(this))
{
}

// --- Convenience methods: request + parsing JSON into a struct ---

void SpotifyApi::getProfile(QObject *context, Callback<spotify::UserProfile> done)
{
    request("GET", "/me", {}, context, [done](const QByteArray &body, const ApiError &error) {
        done(error.isError() ? spotify::UserProfile{}
                             : spotify::UserProfile::fromJson(jsonObject(body)),
             error);
    });
}

void SpotifyApi::getPlaybackState(QObject *context,
                                  Callback<std::optional<spotify::PlaybackState>> done)
{
    request("GET", "/me/player", {}, context, [done](const QByteArray &body, const ApiError &error) {
        // Empty body (204 response): nothing is playing, which is a normal situation.
        if (error.isError() || body.trimmed().isEmpty()) {
            done(std::nullopt, error);
            return;
        }
        done(spotify::PlaybackState::fromJson(jsonObject(body)), error);
    });
}

void SpotifyApi::getDevices(QObject *context, Callback<QList<spotify::Device>> done)
{
    request("GET", "/me/player/devices", {}, context,
            [done](const QByteArray &body, const ApiError &error) {
                done(error.isError() ? QList<spotify::Device>{}
                                     : spotify::Device::listFromJson(jsonObject(body)),
                     error);
            });
}

// --- Library ---

namespace {
// Parsing a "paged" response: a shared wrapper for playlists and tracks.
template <typename T, typename Parser>
SpotifyApi::RawCallback pageParser(SpotifyApi::Callback<spotify::Page<T>> done, Parser parse)
{
    return [done = std::move(done), parse](const QByteArray &body, const ApiError &error) {
        done(error.isError() ? spotify::Page<T>{} : parse(jsonObject(body)), error);
    };
}
}

void SpotifyApi::getMyPlaylists(const QString &nextUrl, QObject *context,
                                Callback<spotify::Page<spotify::Playlist>> done)
{
    request("GET", nextUrl.isEmpty() ? QStringLiteral("/me/playlists?limit=50") : nextUrl, {},
            context, pageParser<spotify::Playlist>(std::move(done), spotify::playlistPageFromJson));
}

void SpotifyApi::getPlaylistTracks(const QString &playlistId, const QString &nextUrl,
                                   QObject *context, Callback<spotify::Page<spotify::Track>> done)
{
    if (!nextUrl.isEmpty()) {
        request("GET", nextUrl, {}, context,
                pageParser<spotify::Track>(std::move(done), spotify::trackPageFromJson));
        return;
    }
    // The new path is /items. If the server answers 404, try the old /tracks.
    const QString id = QString::fromLatin1(QUrl::toPercentEncoding(playlistId));
    QPointer<QObject> ctx(context);
    request("GET", "/playlists/" + id + "/items?limit=100", {}, context,
            [this, id, ctx, done](const QByteArray &body, const ApiError &error) {
                if (error.httpStatus == 404 && ctx) {
                    request("GET", "/playlists/" + id + "/tracks?limit=100", {}, ctx,
                            pageParser<spotify::Track>(done, spotify::trackPageFromJson));
                    return;
                }
                done(error.isError() ? spotify::Page<spotify::Track>{}
                                     : spotify::trackPageFromJson(jsonObject(body)),
                     error);
            });
}

void SpotifyApi::getSavedTracks(const QString &nextUrl, QObject *context,
                                Callback<spotify::Page<spotify::Track>> done)
{
    request("GET", nextUrl.isEmpty() ? QStringLiteral("/me/tracks?limit=50") : nextUrl, {},
            context, pageParser<spotify::Track>(std::move(done), spotify::trackPageFromJson));
}

void SpotifyApi::getAlbumTracks(const spotify::Album &album, const QString &nextUrl,
                                QObject *context, Callback<spotify::Page<spotify::Track>> done)
{
    const QString path = nextUrl.isEmpty()
        ? "/albums/" + QString::fromLatin1(QUrl::toPercentEncoding(album.id)) + "/tracks?limit=50"
        : nextUrl;
    request("GET", path, {}, context,
            pageParser<spotify::Track>(std::move(done), [album](const QJsonObject &obj) {
                return spotify::albumTrackPageFromJson(obj, album);
            }));
}

void SpotifyApi::search(const QString &query, int limit, QObject *context,
                        Callback<spotify::SearchResults> done)
{
    // Encode the query text: spaces, non-ASCII letters and "&" would otherwise break the URL.
    const QString path = QStringLiteral("/search?type=track,artist,album,playlist&limit=%1&q=%2")
                             .arg(limit)
                             .arg(QString::fromLatin1(QUrl::toPercentEncoding(query)));
    request("GET", path, {}, context,
            [done = std::move(done)](const QByteArray &body, const ApiError &error) {
                done(error.isError() ? spotify::SearchResults{}
                                     : spotify::SearchResults::fromJson(jsonObject(body)),
                     error);
            });
}

// --- Playback commands ---
// All work the same way: a request without a useful response; the callback gets only the error.

namespace {
SpotifyApi::RawCallback onlyError(SpotifyApi::DoneCallback done)
{
    return [done](const QByteArray &, const ApiError &error) { done(error); };
}
}

void SpotifyApi::play(QObject *context, DoneCallback done)
{
    request("PUT", "/me/player/play", {}, context, onlyError(std::move(done)));
}

namespace {
QString playPath(const QString &deviceId)
{
    return deviceId.isEmpty()
               ? QStringLiteral("/me/player/play")
               : "/me/player/play?device_id=" + QString::fromLatin1(QUrl::toPercentEncoding(deviceId));
}
}

void SpotifyApi::playContext(const QString &contextUri, const QString &offsetUri,
                             const QString &deviceId, QObject *context, DoneCallback done)
{
    // Body: {"context_uri": "spotify:playlist:…", "offset": {"uri": "spotify:track:…"}}
    QJsonObject body{ { "context_uri", contextUri } };
    if (!offsetUri.isEmpty())
        body.insert("offset", QJsonObject{ { "uri", offsetUri } });
    request("PUT", playPath(deviceId), QJsonDocument(body).toJson(QJsonDocument::Compact), context,
            onlyError(std::move(done)));
}

void SpotifyApi::playUris(const QStringList &uris, int offset, const QString &deviceId,
                          QObject *context, DoneCallback done)
{
    // Body: {"uris": ["spotify:track:…", …], "offset": {"position": 3}}
    const QJsonObject body{ { "uris", QJsonArray::fromStringList(uris) },
                            { "offset", QJsonObject{ { "position", offset } } } };
    request("PUT", playPath(deviceId), QJsonDocument(body).toJson(QJsonDocument::Compact), context,
            onlyError(std::move(done)));
}

void SpotifyApi::pause(QObject *context, DoneCallback done)
{
    request("PUT", "/me/player/pause", {}, context, onlyError(std::move(done)));
}

void SpotifyApi::next(QObject *context, DoneCallback done)
{
    request("POST", "/me/player/next", {}, context, onlyError(std::move(done)));
}

void SpotifyApi::previous(QObject *context, DoneCallback done)
{
    request("POST", "/me/player/previous", {}, context, onlyError(std::move(done)));
}

void SpotifyApi::seek(int positionMs, QObject *context, DoneCallback done)
{
    request("PUT", QStringLiteral("/me/player/seek?position_ms=%1").arg(qMax(0, positionMs)), {},
            context, onlyError(std::move(done)));
}

void SpotifyApi::setShuffle(bool on, QObject *context, DoneCallback done)
{
    request("PUT", QStringLiteral("/me/player/shuffle?state=%1").arg(on ? "true" : "false"), {},
            context, onlyError(std::move(done)));
}

void SpotifyApi::setRepeat(const QString &mode, QObject *context, DoneCallback done)
{
    request("PUT", "/me/player/repeat?state=" + mode, {}, context, onlyError(std::move(done)));
}

void SpotifyApi::setVolume(int percent, QObject *context, DoneCallback done)
{
    request("PUT", QStringLiteral("/me/player/volume?volume_percent=%1").arg(qBound(0, percent, 100)),
            {}, context, onlyError(std::move(done)));
}

void SpotifyApi::transferPlayback(const QString &deviceId, bool play, QObject *context,
                                  DoneCallback done)
{
    // Request body: {"device_ids": ["…"], "play": true}
    const QJsonObject body{ { "device_ids", QJsonArray{ deviceId } }, { "play", play } };
    request("PUT", "/me/player", QJsonDocument(body).toJson(QJsonDocument::Compact), context,
            onlyError(std::move(done)));
}

// --- Low-level part ---

void SpotifyApi::request(const QByteArray &verb, const QString &path, const QByteArray &body,
                         QObject *context, RawCallback done)
{
    Q_ASSERT_X(context, "SpotifyApi::request", "context is required: who gets the response?");
    send(verb, path, body, QPointer<QObject>(context), std::move(done), 1);
}

void SpotifyApi::send(const QByteArray &verb, const QString &path, const QByteArray &body,
                      QPointer<QObject> context, RawCallback done, int attempt)
{
    // page.next arrives as a full URL; everything else is a path relative to kBaseUrl.
    // Full URLs are accepted only from api.spotify.com, so the token never goes to another server.
    QNetworkRequest req(QUrl(path.startsWith(kBaseUrl + '/') ? path : kBaseUrl + path));
    req.setRawHeader("Authorization", "Bearer " + m_auth.accessToken().toUtf8());
    if (!body.isEmpty())
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    // Spotify answers 411 Length Required to PUT/POST without this header, even with an empty body.
    if (verb != "GET")
        req.setHeader(QNetworkRequest::ContentLengthHeader, body.size());

    QNetworkReply *reply = m_network->sendCustomRequest(req, verb, body);

    connect(reply, &QNetworkReply::finished, this,
            [this, reply, verb, path, body, context, done, attempt] {
        reply->deleteLater();

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray responseBody = reply->readAll();
        const bool canRetry = attempt < kMaxAttempts;

        // 401: the access token expired → refresh it and retry when the new one arrives.
        if (status == 401 && canRetry) {
            connect(&m_auth, &SpotifyAuth::accessTokenChanged, this,
                    [=, this] { send(verb, path, body, context, done, attempt + 1); },
                    Qt::SingleShotConnection);
            m_auth.refreshAccessToken();
            return;
        }

        // 429: too many requests → wait Retry-After seconds and retry.
        if (status == 429 && canRetry) {
            const int seconds = qMax(1, reply->rawHeader("Retry-After").toInt());
            qWarning() << "Spotify: rate limited, retrying in" << seconds << "s";
            QTimer::singleShot(seconds * 1000, this,
                               [=, this] { send(verb, path, body, context, done, attempt + 1); });
            return;
        }

        ApiError error;
        if (reply->error() != QNetworkReply::NoError || status >= 400) {
            error.httpStatus = status;
            error.message = errorMessageFrom(responseBody);
            if (error.message.isEmpty())
                error.message = reply->errorString();
        }

        // QPointer becomes nullptr by itself if the receiver was deleted while the request was running.
        // Then there is nobody to give the result to: quietly return.
        if (context)
            done(responseBody, error);
    });
}
