#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <optional>

// Простые структуры с данными Spotify. Никакой логики — только поля и разбор из JSON.
// Каждая умеет создать себя из куска ответа Web API: Track::fromJson(obj).
//
// Почему struct, а не QObject: это просто «значения» (как int или QString) — их можно
// копировать, сравнивать, класть в списки. QObject-ы копировать нельзя.
//
// Форматы ответов: https://developer.spotify.com/documentation/web-api/reference

namespace spotify {

struct Artist {
    QString id;
    QString name;
    QString uri;      // "spotify:artist:…" — можно играть как контекст (популярные треки)
    QUrl imageUrl;    // фото есть только в полных объектах (поиск), в треках — пусто

    static Artist fromJson(const QJsonObject &obj);
};

struct Album {
    QString id;
    QString name;
    QUrl imageUrl;   // самая большая обложка (Spotify отдаёт список от большой к маленькой)
    QString uri;
    QList<Artist> artists;
    QString releaseDate;   // "2001", "2001-11" или "2001-11-26" — точность бывает разной
    int totalTracks = 0;

    QString artistNames() const;

    static Album fromJson(const QJsonObject &obj);
};

struct Track {
    QString id;
    QString uri;         // "spotify:track:…" — так трек передаётся в команды воспроизведения
    QString name;
    QList<Artist> artists;
    Album album;
    int durationMs = 0;

    // «Исполнитель 1, Исполнитель 2» — для подписи под названием.
    QString artistNames() const;

    static Track fromJson(const QJsonObject &obj);
};

struct Playlist {
    QString id;
    QString uri;
    QString name;
    QUrl imageUrl;
    int trackCount = 0;
    QString ownerName;   // кто создал плейлист

    static Playlist fromJson(const QJsonObject &obj);
};

// «Страница» списка. Spotify отдаёт длинные списки частями (по 50–100 штук):
// items — эта часть, next — полный адрес следующей части (пусто, если это последняя),
// total — сколько всего элементов.
template <typename T>
struct Page {
    QList<T> items;
    QString next;
    int total = 0;
};

// Ответ GET /me/playlists
Page<Playlist> playlistPageFromJson(const QJsonObject &response);

// Ответ GET /playlists/{id}/items (раньше /tracks) и GET /me/tracks.
// Каждый элемент — обёртка {"added_at": …, "item"|"track": {сам трек}}.
// Подкасты и удалённые треки (null) пропускаем.
Page<Track> trackPageFromJson(const QJsonObject &response);

// Ответ GET /albums/{id}/tracks: треки идут без обёртки и без поля "album" (альбом и так
// известен), поэтому альбом подставляем сами — для обложки и подписи в списке.
Page<Track> albumTrackPageFromJson(const QJsonObject &response, const Album &album);

// Результаты поиска GET /search?type=track,artist,album,playlist
struct SearchResults {
    QList<Track> tracks;
    QList<Artist> artists;
    QList<Album> albums;
    QList<Playlist> playlists;

    static SearchResults fromJson(const QJsonObject &response);
};

// Устройство Spotify Connect: телефон, компьютер, колонка, librespot…
struct Device {
    QString id;
    QString name;
    QString type;            // "Computer", "Smartphone", "Speaker"…
    bool isActive = false;   // на нём сейчас идёт воспроизведение
    int volumePercent = -1;  // -1 = устройство не сообщает громкость
    bool supportsVolume = false;   // можно ли менять громкость через API (у многих телефонов — нет)

    static Device fromJson(const QJsonObject &obj);
    static QList<Device> listFromJson(const QJsonObject &response);   // ответ /me/player/devices
};

// Ответ GET /v1/me/player — что сейчас играет и где.
struct PlaybackState {
    bool isPlaying = false;
    int progressMs = 0;
    bool shuffle = false;
    QString repeat;               // "off", "track", "context"
    Device device;
    std::optional<Track> track;   // пусто, если играет реклама или подкаст

    static PlaybackState fromJson(const QJsonObject &obj);
};

struct UserProfile {
    QString id;
    QString displayName;
    QString product;   // "premium", "free"… — для управления воспроизведением нужен premium

    static UserProfile fromJson(const QJsonObject &obj);
};

} // namespace spotify
