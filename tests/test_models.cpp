// Юнит-тесты для src/spotify/Models.cpp.
//
// Идея: берём настоящий по форме ответ Spotify (сохранён в tests/data/), разбираем
// нашим кодом и проверяем, что поля заполнились правильно. Если Spotify поменяет формат
// или мы сломаем парсер — тест покажет, где именно.
//
// Qt Test: каждый private slot класса — отдельный тест. QCOMPARE(факт, ожидание).

#include "spotify/Models.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

using namespace spotify;

namespace {
QJsonObject loadJson(const QString &name)
{
    QFile file(QStringLiteral(TEST_DATA_DIR "/") + name);
    if (!file.open(QIODevice::ReadOnly))
        qFatal("Не открыть файл с тестовыми данными: %s", qPrintable(file.fileName()));
    return QJsonDocument::fromJson(file.readAll()).object();
}
}

class TestModels : public QObject
{
    Q_OBJECT

private slots:
    // Страница плейлистов: null пропускается, «items»/«tracks» для счётчика, next/total.
    void playlistPage()
    {
        const Page<Playlist> page = playlistPageFromJson(loadJson("playlists.json"));

        QCOMPARE(page.items.size(), 2);
        QCOMPARE(page.total, 3);
        QCOMPARE(page.next, QStringLiteral("https://api.spotify.com/v1/me/playlists?offset=2&limit=2"));

        QCOMPARE(page.items[0].name, QStringLiteral("Дорога"));
        QCOMPARE(page.items[0].trackCount, 42);
        QCOMPARE(page.items[0].ownerName, QStringLiteral("Тестовый Пользователь"));
        QCOMPARE(page.items[0].imageUrl, QUrl("https://i.scdn.co/image/pl1-640"));

        QCOMPARE(page.items[1].trackCount, 0);
        QVERIFY(page.items[1].imageUrl.isEmpty());
    }

    // Страница треков: поле «item» (новое) и «track» (старое), null и эпизоды пропускаются.
    void trackPage()
    {
        const Page<Track> page = trackPageFromJson(loadJson("playlist_items.json"));

        QCOMPARE(page.items.size(), 2);
        QVERIFY(page.next.isEmpty());   // null → последняя страница
        QCOMPARE(page.total, 4);

        QCOMPARE(page.items[0].name, QStringLiteral("Новый формат"));
        QCOMPARE(page.items[0].album.imageUrl, QUrl("https://i.scdn.co/image/al1"));
        QCOMPARE(page.items[1].uri, QStringLiteral("spotify:track:t2"));
        QCOMPARE(page.items[1].artistNames(), QStringLiteral("Первый, Второй"));
    }

    void playbackStateWithTrack()
    {
        const PlaybackState s = PlaybackState::fromJson(loadJson("player.json"));

        QCOMPARE(s.isPlaying, true);
        QCOMPARE(s.progressMs, 45210);
        QCOMPARE(s.shuffle, false);
        QCOMPARE(s.repeat, QStringLiteral("context"));

        QCOMPARE(s.device.name, QStringLiteral("Ноутбук"));
        QCOMPARE(s.device.type, QStringLiteral("Computer"));
        QCOMPARE(s.device.isActive, true);
        QCOMPARE(s.device.volumePercent, 64);

        QVERIFY(s.track.has_value());
        QCOMPARE(s.track->name, QStringLiteral("Test Song"));
        QCOMPARE(s.track->uri, QStringLiteral("spotify:track:4uLU6hMCjMI75M1A2tKUQC"));
        QCOMPARE(s.track->durationMs, 213573);
        QCOMPARE(s.track->artistNames(), QStringLiteral("Artist One, Artist Two"));
        QCOMPARE(s.track->album.name, QStringLiteral("Test Album"));
        // Должна выбраться первая (самая большая) обложка
        QCOMPARE(s.track->album.imageUrl, QUrl("https://i.scdn.co/image/large640"));
    }

    void playbackStateAdHasNoTrack()
    {
        // Во время рекламы item == null — трека быть не должно, но остальное читается.
        const PlaybackState s = PlaybackState::fromJson(loadJson("player_ad.json"));
        QCOMPARE(s.isPlaying, true);
        QVERIFY(!s.track.has_value());
        QCOMPARE(s.device.name, QStringLiteral("Телефон"));
    }

    void devicesList()
    {
        const QList<Device> devices = Device::listFromJson(loadJson("devices.json"));
        QCOMPARE(devices.size(), 3);
        QCOMPARE(devices[0].name, QStringLiteral("Ноутбук"));
        QCOMPARE(devices[0].isActive, true);
        QCOMPARE(devices[1].name, QStringLiteral("Колонка"));
        QCOMPARE(devices[1].isActive, false);
        QCOMPARE(devices[1].volumePercent, -1);   // volume_percent: null → -1
        QCOMPARE(devices[0].supportsVolume, true);
        QCOMPARE(devices[1].supportsVolume, false);
        // Громкость известна, но менять её нельзя (так ответил ваш телефон: «Cannot control device volume»)
        QCOMPARE(devices[2].volumePercent, 100);
        QCOMPARE(devices[2].supportsVolume, false);
    }

    void profile()
    {
        const UserProfile p = UserProfile::fromJson(loadJson("me.json"));
        QCOMPARE(p.id, QStringLiteral("user123"));
        QCOMPARE(p.displayName, QStringLiteral("Test User"));
        QCOMPARE(p.product, QStringLiteral("premium"));
    }

    void playlistTrackCountOldAndNewField()
    {
        // Старое поле "tracks" и новое "items" — оба должны работать.
        const QJsonObject oldStyle{ { "name", "A" }, { "tracks", QJsonObject{ { "total", 12 } } } };
        const QJsonObject newStyle{ { "name", "B" }, { "items", QJsonObject{ { "total", 7 } } } };
        QCOMPARE(Playlist::fromJson(oldStyle).trackCount, 12);
        QCOMPARE(Playlist::fromJson(newStyle).trackCount, 7);
    }

    // Поиск: четыре раздела, null пропускаются, у альбома — исполнители, дата и число треков.
    void searchResults()
    {
        const SearchResults r = SearchResults::fromJson(loadJson("search.json"));
        QCOMPARE(r.tracks.size(), 1);
        QCOMPARE(r.tracks[0].name, QStringLiteral("Chop Suey!"));
        QCOMPARE(r.tracks[0].album.uri, QStringLiteral("spotify:album:al1"));
        QCOMPARE(r.artists.size(), 1);
        QCOMPARE(r.artists[0].uri, QStringLiteral("spotify:artist:a1"));
        QCOMPARE(r.artists[0].imageUrl, QUrl("https://i.scdn.co/image/artist"));
        QCOMPARE(r.albums.size(), 1);
        QCOMPARE(r.albums[0].artistNames(), QStringLiteral("System Of A Down, Guest"));
        QCOMPARE(r.albums[0].releaseDate, QStringLiteral("2001-09-04"));
        QCOMPARE(r.albums[0].totalTracks, 14);
        QCOMPARE(r.playlists.size(), 1);
        QCOMPARE(r.playlists[0].trackCount, 50);
    }

    // Треки альбома приходят без поля "album" — подставляется переданный альбом.
    void albumTracksGetAlbum()
    {
        Album album;
        album.name = QStringLiteral("Toxicity");
        album.imageUrl = QUrl("https://i.scdn.co/image/big");
        const QJsonObject response{
            { "next", QJsonValue::Null },
            { "total", 1 },
            { "items", QJsonArray{ QJsonObject{ { "id", "t1" }, { "name", "Prison Song" } } } },
        };
        const Page<Track> page = albumTrackPageFromJson(response, album);
        QCOMPARE(page.items.size(), 1);
        QCOMPARE(page.items[0].album.name, QStringLiteral("Toxicity"));
        QCOMPARE(page.items[0].album.imageUrl, album.imageUrl);
        QVERIFY(page.next.isEmpty());
    }

    void emptyJsonDoesNotCrash()
    {
        // Пустой объект — всё по умолчанию, без падений.
        const PlaybackState s = PlaybackState::fromJson({});
        QCOMPARE(s.isPlaying, false);
        QVERIFY(!s.track.has_value());
        QCOMPARE(s.repeat, QStringLiteral("off"));
    }
};

QTEST_GUILESS_MAIN(TestModels)
#include "test_models.moc"
