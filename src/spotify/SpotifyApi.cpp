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
constexpr int kMaxAttempts = 3;   // первая попытка + до двух повторов (401/429)

// Spotify присылает ошибки так: {"error": {"status": 404, "message": "No active device found"}}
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

// --- Удобные методы: запрос + разбор JSON в структуру ---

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
        // Пустое тело (ответ 204) — ничего не играет, это нормальная ситуация.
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

// --- Команды воспроизведения ---
// Все устроены одинаково: запрос без полезного ответа, в callback отдаём только ошибку.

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

void SpotifyApi::setVolume(int percent, QObject *context, DoneCallback done)
{
    request("PUT", QStringLiteral("/me/player/volume?volume_percent=%1").arg(qBound(0, percent, 100)),
            {}, context, onlyError(std::move(done)));
}

void SpotifyApi::transferPlayback(const QString &deviceId, bool play, QObject *context,
                                  DoneCallback done)
{
    // Тело запроса: {"device_ids": ["…"], "play": true}
    const QJsonObject body{ { "device_ids", QJsonArray{ deviceId } }, { "play", play } };
    request("PUT", "/me/player", QJsonDocument(body).toJson(QJsonDocument::Compact), context,
            onlyError(std::move(done)));
}

// --- Низкоуровневая часть ---

void SpotifyApi::request(const QByteArray &verb, const QString &path, const QByteArray &body,
                         QObject *context, RawCallback done)
{
    Q_ASSERT_X(context, "SpotifyApi::request", "context обязателен: кому отдать ответ?");
    send(verb, path, body, QPointer<QObject>(context), std::move(done), 1);
}

void SpotifyApi::send(const QByteArray &verb, const QString &path, const QByteArray &body,
                      QPointer<QObject> context, RawCallback done, int attempt)
{
    QNetworkRequest req(QUrl(kBaseUrl + path));
    req.setRawHeader("Authorization", "Bearer " + m_auth.accessToken().toUtf8());
    if (!body.isEmpty())
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    // Spotify отвечает 411 Length Required на PUT/POST без этого заголовка, даже с пустым телом.
    if (verb != "GET")
        req.setHeader(QNetworkRequest::ContentLengthHeader, body.size());

    QNetworkReply *reply = m_network->sendCustomRequest(req, verb, body);

    connect(reply, &QNetworkReply::finished, this,
            [this, reply, verb, path, body, context, done, attempt] {
        reply->deleteLater();

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray responseBody = reply->readAll();
        const bool canRetry = attempt < kMaxAttempts;

        // 401: access-токен истёк → обновить и повторить, когда придёт новый.
        if (status == 401 && canRetry) {
            connect(&m_auth, &SpotifyAuth::accessTokenChanged, this,
                    [=, this] { send(verb, path, body, context, done, attempt + 1); },
                    Qt::SingleShotConnection);
            m_auth.refreshAccessToken();
            return;
        }

        // 429: слишком много запросов → подождать Retry-After секунд и повторить.
        if (status == 429 && canRetry) {
            const int seconds = qMax(1, reply->rawHeader("Retry-After").toInt());
            qWarning() << "Spotify: лимит запросов, повтор через" << seconds << "с";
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

        // QPointer сам становится nullptr, если объект-получатель удалили, пока шёл запрос.
        // Тогда результат просто некому отдать — молча выходим.
        if (context)
            done(responseBody, error);
    });
}
