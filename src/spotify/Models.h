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

    static Artist fromJson(const QJsonObject &obj);
};

struct Album {
    QString id;
    QString name;
    QUrl imageUrl;   // the smallest cover that is still sharp in the island (~300 px)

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

// Response of GET /me/player/queue: what plays next. Podcast episodes are skipped.
QList<Track> queueFromJson(const QJsonObject &response);

// A Spotify Connect device: phone, computer, speaker…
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

} // namespace spotify
