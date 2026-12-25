#pragma once

#include "Models.h"

#include <QByteArray>
#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>
#include <optional>

class QNetworkAccessManager;
class SpotifyAuth;

namespace spotify {

// Request error. httpStatus == 0 and an empty message mean no error.
struct ApiError {
    int httpStatus = 0;   // 401, 404, 429, … or 0 if the network is unavailable
    QString message;

    bool isError() const { return httpStatus != 0 || !message.isEmpty(); }
};

} // namespace spotify

// Spotify Web API client: sends HTTP requests to https://api.spotify.com/v1/…
// and turns JSON responses into the structs from Models.h.
//
// All methods are asynchronous: they return immediately, and the result arrives in a callback
// (the function you passed) when the server answers. The `context` argument (required) is the
// receiver object: if it is deleted before the answer, the callback is not called
// (so a deleted object is never accessed).
//
// What the class does itself so the calling code stays simple:
//   401 Unauthorized  → asks SpotifyAuth to refresh the token and retries the request once;
//   429 Too Many Requests → remembers until when Spotify asked to wait (Retry-After) and sends NOTHING
//                           until then (see m_blockedUntil). A short wait (≤ 30 s) is simply waited out
//                           and the request is retried; a long one (Spotify can ban an app for hours)
//                           fails the requests at once with a clear message instead of piling up retries;
//   204 No Content    → not an error: e.g. "nothing is playing right now".
class SpotifyApi : public QObject
{
    Q_OBJECT

public:
    template <typename T>
    using Callback = std::function<void(const T &result, const spotify::ApiError &error)>;

    SpotifyApi(SpotifyAuth &auth, QNetworkAccessManager &network, QObject *parent = nullptr);

    // GET /v1/me/player: what is playing. An empty optional = no active playback.
    void getPlaybackState(QObject *context, Callback<std::optional<spotify::PlaybackState>> done);

    // GET /v1/me/player/devices: the list of Spotify Connect devices
    void getDevices(QObject *context, Callback<QList<spotify::Device>> done);

    // GET /me/player/queue: the next tracks
    void getQueue(QObject *context, Callback<QList<spotify::Track>> done);

    // GET /me/library/contains: is the track in "Liked Songs"?
    void isSaved(const QString &uri, QObject *context, Callback<bool> done);

    // --- Playback commands (Premium required) ---
    // A command's response is only "worked or not", so the callback takes a single error.
    // Common errors: 404 "No active device" (Spotify is not open anywhere),
    //                403 "Restriction violated" (e.g. "previous" on the first track).
    using DoneCallback = std::function<void(const spotify::ApiError &error)>;

    void play(QObject *context, DoneCallback done);                    // PUT  /me/player/play
    void pause(QObject *context, DoneCallback done);                   // PUT  /me/player/pause
    void next(QObject *context, DoneCallback done);                    // POST /me/player/next
    void previous(QObject *context, DoneCallback done);                // POST /me/player/previous
    void seek(int positionMs, QObject *context, DoneCallback done);    // PUT  /me/player/seek
    void setVolume(int percent, QObject *context, DoneCallback done);  // PUT  /me/player/volume
    void setShuffle(bool on, QObject *context, DoneCallback done);     // PUT  /me/player/shuffle
    // mode: "off", "context" (repeat the playlist/album) or "track" (repeat the track)
    void setRepeat(const QString &mode, QObject *context, DoneCallback done);  // PUT /me/player/repeat
    // PUT or DELETE /me/library: add to "Liked Songs" or remove
    void setSaved(const QString &uri, bool saved, QObject *context, DoneCallback done);
    // PUT /me/player: move playback to another Spotify Connect device
    void transferPlayback(const QString &deviceId, bool play, QObject *context, DoneCallback done);

    // Low-level request; the methods above are built on it.
    // path is relative to https://api.spotify.com/v1, e.g. "/me/player/next".
    // done receives the response body (may be empty for 204) and the error.
    using RawCallback = std::function<void(const QByteArray &body, const spotify::ApiError &error)>;
    void request(const QByteArray &verb, const QString &path, const QByteArray &body,
                 QObject *context, RawCallback done);

private:
    void send(const QByteArray &verb, const QString &path, const QByteArray &body,
              QPointer<QObject> context, RawCallback done, int attempt);

    // Fails a request without sending it: Spotify asked us to wait until m_blockedUntil.
    void failRateLimited(QPointer<QObject> context, RawCallback done);

    SpotifyAuth &m_auth;
    QNetworkAccessManager &m_network;
    // Until when Spotify told us not to send requests (429 + Retry-After). Shared by ALL requests:
    // otherwise the polling would keep knocking during a ban, and every knock is a new 429.
    QDateTime m_blockedUntil;
};
