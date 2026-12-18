#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <optional>

// Plain structs with Spotify data. No logic: only fields and JSON parsing.
// Each one can build itself from a piece of a Web API response: Track::fromJson(obj).
//
// Why struct and not QObject: these are just "values" (like int or QString) that can be
// copied, compared and put into lists. QObjects cannot be copied.
//
// Response formats: https://developer.spotify.com/documentation/web-api/reference

namespace spotify {

struct Artist {
    QString id;
    QString name;
    QString uri;      // "spotify:artist:…": can be played as a context (top tracks)
    QUrl imageUrl;    // the photo exists only in full objects (search); empty in tracks

    static Artist fromJson(const QJsonObject &obj);
};

struct Album {
    QString id;
    QString name;
    QUrl imageUrl;   // the largest cover (Spotify lists them from large to small)
    QString uri;
    QList<Artist> artists;
    QString releaseDate;   // "2001", "2001-11" or "2001-11-26": precision varies
    int totalTracks = 0;

    QString artistNames() const;

    static Album fromJson(const QJsonObject &obj);
};

struct Track {
    QString id;
    QString uri;         // "spotify:track:…": how a track is passed to playback commands
    QString name;
    QList<Artist> artists;
    Album album;
    int durationMs = 0;

    // "Artist 1, Artist 2", for the line under the title.
    QString artistNames() const;

    static Track fromJson(const QJsonObject &obj);
};

struct Playlist {
    QString id;
    QString uri;
    QString name;
    QUrl imageUrl;
    int trackCount = 0;
    QString ownerName;   // who created the playlist

    static Playlist fromJson(const QJsonObject &obj);
};

// A "page" of a list. Spotify returns long lists in parts (50–100 items each):
// items is this part, next is the full URL of the next part (empty if this is the last one),
// total is the total number of items.
template <typename T>
struct Page {
    QList<T> items;
    QString next;
    int total = 0;
};

// Response of GET /me/playlists
Page<Playlist> playlistPageFromJson(const QJsonObject &response);

// Response of GET /playlists/{id}/items (formerly /tracks) and GET /me/tracks.
// Each element is a wrapper {"added_at": …, "item"|"track": {the track itself}}.
// Podcasts and removed tracks (null) are skipped.
Page<Track> trackPageFromJson(const QJsonObject &response);

// Response of GET /albums/{id}/tracks: tracks come without a wrapper and without an "album" field (the
// album is already known), so we fill in the album ourselves, for the cover and the list subtitle.
Page<Track> albumTrackPageFromJson(const QJsonObject &response, const Album &album);

// Search results of GET /search?type=track,artist,album,playlist
struct SearchResults {
    QList<Track> tracks;
    QList<Artist> artists;
    QList<Album> albums;
    QList<Playlist> playlists;

    static SearchResults fromJson(const QJsonObject &response);
};

// A Spotify Connect device: phone, computer, speaker, librespot…
struct Device {
    QString id;
    QString name;
    QString type;            // "Computer", "Smartphone", "Speaker"…
    bool isActive = false;   // playback is currently on this device
    int volumePercent = -1;  // -1 = the device does not report its volume
    bool supportsVolume = false;   // whether the volume can be changed via the API (many phones cannot)

    static Device fromJson(const QJsonObject &obj);
    static QList<Device> listFromJson(const QJsonObject &response);   // response of /me/player/devices
};

// Response of GET /v1/me/player: what is playing and where.
struct PlaybackState {
    bool isPlaying = false;
    int progressMs = 0;
    bool shuffle = false;
    QString repeat;               // "off", "track", "context"
    Device device;
    std::optional<Track> track;   // empty if an ad or a podcast is playing

    static PlaybackState fromJson(const QJsonObject &obj);
};

struct UserProfile {
    QString id;
    QString displayName;
    QString product;   // "premium", "free"…: controlling playback requires premium

    static UserProfile fromJson(const QJsonObject &obj);
};

} // namespace spotify
