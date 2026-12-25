#include "Models.h"

#include <QJsonArray>

namespace spotify {

namespace {
// In Spotify responses images are an array [{url, width, height}, …] from large (640) to small (64).
// The island shows the cover at about 104 points, so the 640 px one would only waste memory.
constexpr int kMinCoverPx = 200;

QUrl coverFrom(const QJsonObject &album)
{
    QUrl best;
    for (const QJsonValue &v : album.value("images").toArray()) {
        const QJsonObject image = v.toObject();
        // The first one always fits; a smaller one replaces it while it is still large enough.
        if (best.isEmpty() || image.value("width").toInt() >= kMinCoverPx)
            best = QUrl(image.value("url").toString());
    }
    return best;
}
}

Artist Artist::fromJson(const QJsonObject &obj)
{
    return { obj.value("id").toString(), obj.value("name").toString() };
}

Album Album::fromJson(const QJsonObject &obj)
{
    return { obj.value("id").toString(), obj.value("name").toString(), coverFrom(obj) };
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

QList<Track> queueFromJson(const QJsonObject &response)
{
    QList<Track> tracks;
    for (const QJsonValue &v : response.value("queue").toArray()) {
        const QJsonObject obj = v.toObject();
        if (obj.value("type").toString(QStringLiteral("track")) == QLatin1String("track") && !obj.isEmpty())
            tracks.append(Track::fromJson(obj));
    }
    return tracks;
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

} // namespace spotify
