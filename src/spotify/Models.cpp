#include "Models.h"

#include <QJsonArray>

namespace spotify {

namespace {
// In Spotify responses images are an array [{url, width, height}, …]; the first is the largest.
QUrl firstImage(const QJsonObject &obj)
{
    const QJsonArray images = obj.value("images").toArray();
    if (images.isEmpty())
        return {};
    return QUrl(images.first().toObject().value("url").toString());
}
}

Artist Artist::fromJson(const QJsonObject &obj)
{
    return { obj.value("id").toString(), obj.value("name").toString(),
             obj.value("uri").toString(), firstImage(obj) };
}

Album Album::fromJson(const QJsonObject &obj)
{
    Album a;
    a.id = obj.value("id").toString();
    a.name = obj.value("name").toString();
    a.imageUrl = firstImage(obj);
    a.uri = obj.value("uri").toString();
    a.releaseDate = obj.value("release_date").toString();
    a.totalTracks = obj.value("total_tracks").toInt();
    for (const QJsonValue &artist : obj.value("artists").toArray())
        a.artists.append(Artist::fromJson(artist.toObject()));
    return a;
}

QString Album::artistNames() const
{
    QStringList names;
    for (const Artist &a : artists)
        names.append(a.name);
    return names.join(QStringLiteral(", "));
}

Track Track::fromJson(const QJsonObject &obj)
{
    Track t;
    t.id = obj.value("id").toString();
    t.uri = obj.value("uri").toString();
    t.name = obj.value("name").toString();
    t.durationMs = obj.value("duration_ms").toInt();
    t.album = Album::fromJson(obj.value("album").toObject());
    for (const QJsonValue &artist : obj.value("artists").toArray())
        t.artists.append(Artist::fromJson(artist.toObject()));
    return t;
}

QString Track::artistNames() const
{
    QStringList names;
    for (const Artist &a : artists)
        names.append(a.name);
    return names.join(QStringLiteral(", "));
}

Playlist Playlist::fromJson(const QJsonObject &obj)
{
    Playlist p;
    p.id = obj.value("id").toString();
    p.uri = obj.value("uri").toString();
    p.name = obj.value("name").toString();
    p.imageUrl = firstImage(obj);
    // Track count: the field used to be called "tracks", newer responses use "items".
    // Read both so we do not break when the API changes.
    const QJsonObject counter = obj.contains("items") ? obj.value("items").toObject()
                                                      : obj.value("tracks").toObject();
    p.trackCount = counter.value("total").toInt();
    p.ownerName = obj.value("owner").toObject().value("display_name").toString();
    return p;
}

Page<Playlist> playlistPageFromJson(const QJsonObject &response)
{
    Page<Playlist> page;
    page.next = response.value("next").toString();   // null → empty string
    page.total = response.value("total").toInt();
    for (const QJsonValue &v : response.value("items").toArray()) {
        if (v.isObject())   // can be null if the playlist is unavailable
            page.items.append(Playlist::fromJson(v.toObject()));
    }
    return page;
}

Page<Track> trackPageFromJson(const QJsonObject &response)
{
    Page<Track> page;
    page.next = response.value("next").toString();
    page.total = response.value("total").toInt();
    for (const QJsonValue &v : response.value("items").toArray()) {
        const QJsonObject wrapper = v.toObject();
        // In 2026 Spotify renamed the "track" field to "item"; read both.
        const QJsonValue inner = wrapper.contains("item") ? wrapper.value("item")
                                                          : wrapper.value("track");
        if (!inner.isObject())
            continue;   // null: the track was removed from Spotify
        const QJsonObject obj = inner.toObject();
        const QString type = obj.value("type").toString();
        if (!type.isEmpty() && type != QLatin1String("track"))
            continue;   // a podcast episode: not shown yet
        page.items.append(Track::fromJson(obj));
    }
    return page;
}

Page<Track> albumTrackPageFromJson(const QJsonObject &response, const Album &album)
{
    Page<Track> page;
    page.next = response.value("next").toString();
    page.total = response.value("total").toInt();
    for (const QJsonValue &v : response.value("items").toArray()) {
        if (!v.isObject())
            continue;
        Track t = Track::fromJson(v.toObject());
        t.album = album;
        page.items.append(t);
    }
    return page;
}

SearchResults SearchResults::fromJson(const QJsonObject &response)
{
    // Each type is a separate "page": {"tracks": {"items": […]}, "artists": {…}, …}.
    // Lists may contain null (unavailable items); skip them.
    const auto items = [&](const char *key) { return response.value(key).toObject().value("items").toArray(); };
    SearchResults r;
    for (const QJsonValue &v : items("tracks"))
        if (v.isObject())
            r.tracks.append(Track::fromJson(v.toObject()));
    for (const QJsonValue &v : items("artists"))
        if (v.isObject())
            r.artists.append(Artist::fromJson(v.toObject()));
    for (const QJsonValue &v : items("albums"))
        if (v.isObject())
            r.albums.append(Album::fromJson(v.toObject()));
    for (const QJsonValue &v : items("playlists"))
        if (v.isObject())
            r.playlists.append(Playlist::fromJson(v.toObject()));
    return r;
}

Device Device::fromJson(const QJsonObject &obj)
{
    Device d;
    d.id = obj.value("id").toString();
    d.name = obj.value("name").toString();
    d.type = obj.value("type").toString();
    d.isActive = obj.value("is_active").toBool();
    // volume_percent may be null; then toInt(-1) returns -1
    d.volumePercent = obj.value("volume_percent").toInt(-1);
    // If the field is missing (older responses), assume it is allowed since the volume is known at all.
    d.supportsVolume = obj.value("supports_volume").toBool(d.volumePercent >= 0);
    return d;
}

QList<Device> Device::listFromJson(const QJsonObject &response)
{
    QList<Device> devices;
    for (const QJsonValue &v : response.value("devices").toArray())
        devices.append(fromJson(v.toObject()));
    return devices;
}

PlaybackState PlaybackState::fromJson(const QJsonObject &obj)
{
    PlaybackState s;
    s.isPlaying = obj.value("is_playing").toBool();
    s.progressMs = obj.value("progress_ms").toInt();
    s.shuffle = obj.value("shuffle_state").toBool();
    s.repeat = obj.value("repeat_state").toString(QStringLiteral("off"));
    s.device = Device::fromJson(obj.value("device").toObject());

    // "item" is a track only if currently_playing_type == "track".
    // For ads item == null; for podcasts it is an episode with a different structure.
    const QJsonValue item = obj.value("item");
    const QString type = obj.value("currently_playing_type").toString(QStringLiteral("track"));
    if (item.isObject() && type == QLatin1String("track"))
        s.track = Track::fromJson(item.toObject());
    return s;
}

UserProfile UserProfile::fromJson(const QJsonObject &obj)
{
    return { obj.value("id").toString(),
             obj.value("display_name").toString(),
             obj.value("product").toString() };
}

} // namespace spotify
