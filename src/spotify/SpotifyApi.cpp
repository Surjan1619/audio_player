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
// A 429 with a wait up to this long is waited out and the request retried (Spotify's normal
// rolling 30-second limit). Longer means "banned for a while": requests fail with a message.
constexpr int kMaxRetryWaitSeconds = 30;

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

SpotifyApi::SpotifyApi(SpotifyAuth &auth, QNetworkAccessManager &network, QObject *parent)
    : QObject(parent)
    , m_auth(auth)
    , m_network(network)
{
}

// --- Convenience methods: request + parsing JSON into a struct ---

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

void SpotifyApi::getQueue(QObject *context, Callback<QList<spotify::Track>> done)
{
    request("GET", "/me/player/queue", {}, context, [done](const QByteArray &body, const ApiError &error) {
        done(error.isError() ? QList<spotify::Track>{} : spotify::queueFromJson(jsonObject(body)), error);
    });
}

namespace {
QString libraryQuery(const QString &uri)
{
    return "?uris=" + QString::fromLatin1(QUrl::toPercentEncoding(uri));
}
}

void SpotifyApi::isSaved(const QString &uri, QObject *context, Callback<bool> done)
{
    // The answer is a list with one value per uri: [true]
    request("GET", "/me/library/contains" + libraryQuery(uri), {}, context,
            [done](const QByteArray &body, const ApiError &error) {
                done(QJsonDocument::fromJson(body).array().at(0).toBool(), error);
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

void SpotifyApi::setSaved(const QString &uri, bool saved, QObject *context, DoneCallback done)
{
    request(saved ? "PUT" : "DELETE", "/me/library" + libraryQuery(uri), {}, context, onlyError(std::move(done)));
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

void SpotifyApi::failRateLimited(QPointer<QObject> context, RawCallback done)
{
    ApiError error;
    error.httpStatus = 429;
    error.message = QStringLiteral("Too many requests: Spotify asks to wait until %1")
                        .arg(m_blockedUntil.toString(QStringLiteral("HH:mm")));
    // Asynchronously, like a real answer: callers never get their callback before request() returns.
    QTimer::singleShot(0, this, [context, done, error] {
        if (context)
            done({}, error);
    });
}

void SpotifyApi::send(const QByteArray &verb, const QString &path, const QByteArray &body,
                      QPointer<QObject> context, RawCallback done, int attempt)
{
    // Spotify asked us to wait: do not even send (a request during a ban is just another 429).
    if (m_blockedUntil.isValid() && QDateTime::currentDateTime() < m_blockedUntil) {
        failRateLimited(context, std::move(done));
        return;
    }

    QNetworkRequest req(QUrl(kBaseUrl + path));
    req.setRawHeader("Authorization", "Bearer " + m_auth.accessToken().toUtf8());
    if (!body.isEmpty())
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    // Spotify answers 411 Length Required to PUT/POST without this header, even with an empty body.
    if (verb != "GET")
        req.setHeader(QNetworkRequest::ContentLengthHeader, body.size());

    QNetworkReply *reply = m_network.sendCustomRequest(req, verb, body);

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

        // 429: too many requests. Block ALL requests until Retry-After; retry this one only
        // if the wait is short, otherwise fail it (see kMaxRetryWaitSeconds).
        if (status == 429) {
            const int seconds = qMax(1, reply->rawHeader("Retry-After").toInt());
            const QDateTime until = QDateTime::currentDateTime().addSecs(seconds);
            if (!m_blockedUntil.isValid() || until > m_blockedUntil) {
                // Logged once per block, not once per request.
                if (!m_blockedUntil.isValid() || QDateTime::currentDateTime() >= m_blockedUntil)
                    qWarning().noquote() << "Spotify: rate limited for" << seconds << "s, until"
                                         << until.toString(Qt::ISODate);
                m_blockedUntil = until;
            }
            if (canRetry && seconds <= kMaxRetryWaitSeconds) {
                // +250 ms: the timer must not fire a hair before m_blockedUntil and fail its own retry.
                QTimer::singleShot(seconds * 1000 + 250, this,
                                   [=, this] { send(verb, path, body, context, done, attempt + 1); });
            } else {
                failRateLimited(context, done);
            }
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
