#include "Models.h"

#include <QJsonArray>

namespace spotify {

namespace {
// В ответах Spotify картинки — массив [{url, width, height}, …], первая — самая большая.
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
    // Количество треков: раньше поле называлось "tracks", в новых ответах встречается "items".
    // Читаем оба, чтобы не сломаться при изменении API.
    const QJsonObject counter = obj.contains("items") ? obj.value("items").toObject()
                                                      : obj.value("tracks").toObject();
    p.trackCount = counter.value("total").toInt();
    p.ownerName = obj.value("owner").toObject().value("display_name").toString();
    return p;
}

Page<Playlist> playlistPageFromJson(const QJsonObject &response)
{
    Page<Playlist> page;
    page.next = response.value("next").toString();   // null → пустая строка
    page.total = response.value("total").toInt();
    for (const QJsonValue &v : response.value("items").toArray()) {
        if (v.isObject())   // бывает null, если плейлист недоступен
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
        // В 2026 Spotify переименовал поле "track" в "item"; читаем оба.
        const QJsonValue inner = wrapper.contains("item") ? wrapper.value("item")
                                                          : wrapper.value("track");
        if (!inner.isObject())
            continue;   // null — трек удалён из Spotify
        const QJsonObject obj = inner.toObject();
        const QString type = obj.value("type").toString();
        if (!type.isEmpty() && type != QLatin1String("track"))
            continue;   // эпизод подкаста — пока не показываем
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
    // Каждый тип — отдельная «страница»: {"tracks": {"items": […]}, "artists": {…}, …}.
    // В списках бывают null (недоступные элементы) — их пропускаем.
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
    // volume_percent может быть null — тогда toInt(-1) вернёт -1
    d.volumePercent = obj.value("volume_percent").toInt(-1);
    // Если поля нет (старые ответы) — считаем, что можно, раз громкость вообще известна.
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

    // "item" — это трек, только если currently_playing_type == "track".
    // Для рекламы item == null, для подкаста там эпизод с другой структурой.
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
