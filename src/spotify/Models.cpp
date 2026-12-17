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
    return { obj.value("id").toString(), obj.value("name").toString() };
}

Album Album::fromJson(const QJsonObject &obj)
{
    return { obj.value("id").toString(), obj.value("name").toString(), firstImage(obj) };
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
    return p;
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
