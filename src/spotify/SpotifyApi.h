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
//   429 Too Many Requests → waits as many seconds as the server said (Retry-After) and retries;
//   204 No Content    → not an error: e.g. "nothing is playing right now".
class SpotifyApi : public QObject
{
    Q_OBJECT

public:
    template <typename T>
    using Callback = std::function<void(const T &result, const spotify::ApiError &error)>;

    explicit SpotifyApi(SpotifyAuth &auth, QObject *parent = nullptr);

    // GET /v1/me: the user profile
    void getProfile(QObject *context, Callback<spotify::UserProfile> done);

    // GET /v1/me/player: what is playing. An empty optional = no active playback.
    void getPlaybackState(QObject *context, Callback<std::optional<spotify::PlaybackState>> done);

    // GET /v1/me/player/devices: the list of Spotify Connect devices
    void getDevices(QObject *context, Callback<QList<spotify::Device>> done);

    // --- Library (stage 6) ---
    // Lists arrive in pages. The first call uses an empty nextUrl; to get the next
    // page, pass page.next from the previous response.

    // GET /me/playlists: your playlists (created and saved)
    void getMyPlaylists(const QString &nextUrl, QObject *context,
                        Callback<spotify::Page<spotify::Playlist>> done);
    // GET /playlists/{id}/items: playlist tracks. If the server does not know /items (old API),
    // the request is retried at the old /tracks path automatically.
    void getPlaylistTracks(const QString &playlistId, const QString &nextUrl, QObject *context,
                           Callback<spotify::Page<spotify::Track>> done);
    // GET /me/tracks: "Liked Songs"
    void getSavedTracks(const QString &nextUrl, QObject *context,
                        Callback<spotify::Page<spotify::Track>> done);

    // GET /albums/{id}/tracks: album tracks (album is needed to fill in the cover for the tracks)
    void getAlbumTracks(const spotify::Album &album, const QString &nextUrl, QObject *context,
                        Callback<spotify::Page<spotify::Track>> done);

    // GET /search: search tracks, artists, albums and playlists at once.
    // limit: how many of each type (Spotify allows apps in development mode
    // at most 10).
    void search(const QString &query, int limit, QObject *context,
                Callback<spotify::SearchResults> done);

    // --- Playback commands (Premium required) ---
    // A command's response is only "worked or not", so the callback takes a single error.
    // Common errors: 404 "No active device" (Spotify is not open anywhere),
    //                403 "Restriction violated" (e.g. "previous" on the first track).
    using DoneCallback = std::function<void(const spotify::ApiError &error)>;

    void play(QObject *context, DoneCallback done);                    // PUT  /me/player/play
    // PUT /me/player/play with a body: play a playlist/album (contextUri) starting from track offsetUri.
    // deviceId: on which device (empty = the active one).
    void playContext(const QString &contextUri, const QString &offsetUri, const QString &deviceId,
                     QObject *context, DoneCallback done);
    // The same, but with a list of tracks (for "Liked Songs", which have no context_uri).
    void playUris(const QStringList &uris, int offset, const QString &deviceId,
                  QObject *context, DoneCallback done);
    void pause(QObject *context, DoneCallback done);                   // PUT  /me/player/pause
    void next(QObject *context, DoneCallback done);                    // POST /me/player/next
    void previous(QObject *context, DoneCallback done);                // POST /me/player/previous
    void seek(int positionMs, QObject *context, DoneCallback done);    // PUT  /me/player/seek
    void setVolume(int percent, QObject *context, DoneCallback done);  // PUT  /me/player/volume
    void setShuffle(bool on, QObject *context, DoneCallback done);     // PUT  /me/player/shuffle
    // mode: "off", "context" (repeat the playlist/album) or "track" (repeat the track)
    void setRepeat(const QString &mode, QObject *context, DoneCallback done);  // PUT /me/player/repeat
    // PUT /me/player: move playback to another Spotify Connect device
    void transferPlayback(const QString &deviceId, bool play, QObject *context, DoneCallback done);

    // Low-level request; the methods above are built on it.
    // path is relative to https://api.spotify.com/v1, e.g. "/me/player/next",
    // or a full URL starting with https://api.spotify.com/v1 (that is how page.next arrives).
    // done receives the response body (may be empty for 204) and the error.
    using RawCallback = std::function<void(const QByteArray &body, const spotify::ApiError &error)>;
    void request(const QByteArray &verb, const QString &path, const QByteArray &body,
                 QObject *context, RawCallback done);

private:
    void send(const QByteArray &verb, const QString &path, const QByteArray &body,
              QPointer<QObject> context, RawCallback done, int attempt);

    SpotifyAuth &m_auth;
    QNetworkAccessManager *m_network = nullptr;
};
