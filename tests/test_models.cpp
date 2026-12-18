// Unit tests for src/spotify/Models.cpp.
//
// The idea: take a Spotify response of the real shape (saved in tests/data/), parse it
// with our code and check that the fields are filled correctly. If Spotify changes the format
// or we break the parser, the test shows exactly where.
//
// Qt Test: every private slot of the class is a separate test. QCOMPARE(actual, expected).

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
        qFatal("Cannot open the test data file: %s", qPrintable(file.fileName()));
    return QJsonDocument::fromJson(file.readAll()).object();
}
}

class TestModels : public QObject
{
    Q_OBJECT

private slots:
    // Playlists page: null is skipped, "items"/"tracks" for the counter, next/total.
    void playlistPage()
    {
        const Page<Playlist> page = playlistPageFromJson(loadJson("playlists.json"));

        QCOMPARE(page.items.size(), 2);
        QCOMPARE(page.total, 3);
        QCOMPARE(page.next, QStringLiteral("https://api.spotify.com/v1/me/playlists?offset=2&limit=2"));

        QCOMPARE(page.items[0].name, QStringLiteral("Road Trip"));
        QCOMPARE(page.items[0].trackCount, 42);
        QCOMPARE(page.items[0].ownerName, QStringLiteral("Test User"));
        QCOMPARE(page.items[0].imageUrl, QUrl("https://i.scdn.co/image/pl1-640"));

        QCOMPARE(page.items[1].trackCount, 0);
        QVERIFY(page.items[1].imageUrl.isEmpty());
    }

    // Tracks page: the "item" field (new) and "track" (old); null and episodes are skipped.
    void trackPage()
    {
        const Page<Track> page = trackPageFromJson(loadJson("playlist_items.json"));

        QCOMPARE(page.items.size(), 2);
        QVERIFY(page.next.isEmpty());   // null → the last page
        QCOMPARE(page.total, 4);

        QCOMPARE(page.items[0].name, QStringLiteral("New Format"));
        QCOMPARE(page.items[0].album.imageUrl, QUrl("https://i.scdn.co/image/al1"));
        QCOMPARE(page.items[1].uri, QStringLiteral("spotify:track:t2"));
        QCOMPARE(page.items[1].artistNames(), QStringLiteral("First, Second"));
    }

    void playbackStateWithTrack()
    {
        const PlaybackState s = PlaybackState::fromJson(loadJson("player.json"));

        QCOMPARE(s.isPlaying, true);
        QCOMPARE(s.progressMs, 45210);
        QCOMPARE(s.shuffle, false);
        QCOMPARE(s.repeat, QStringLiteral("context"));

        QCOMPARE(s.device.name, QStringLiteral("Laptop"));
        QCOMPARE(s.device.type, QStringLiteral("Computer"));
        QCOMPARE(s.device.isActive, true);
        QCOMPARE(s.device.volumePercent, 64);

        QVERIFY(s.track.has_value());
        QCOMPARE(s.track->name, QStringLiteral("Test Song"));
        QCOMPARE(s.track->uri, QStringLiteral("spotify:track:4uLU6hMCjMI75M1A2tKUQC"));
        QCOMPARE(s.track->durationMs, 213573);
        QCOMPARE(s.track->artistNames(), QStringLiteral("Artist One, Artist Two"));
        QCOMPARE(s.track->album.name, QStringLiteral("Test Album"));
        // The first (largest) cover must be chosen
        QCOMPARE(s.track->album.imageUrl, QUrl("https://i.scdn.co/image/large640"));
    }

    void playbackStateAdHasNoTrack()
    {
        // During an ad item == null: there must be no track, but the rest is still read.
        const PlaybackState s = PlaybackState::fromJson(loadJson("player_ad.json"));
        QCOMPARE(s.isPlaying, true);
        QVERIFY(!s.track.has_value());
        QCOMPARE(s.device.name, QStringLiteral("Phone"));
    }

    void devicesList()
    {
        const QList<Device> devices = Device::listFromJson(loadJson("devices.json"));
        QCOMPARE(devices.size(), 3);
        QCOMPARE(devices[0].name, QStringLiteral("Laptop"));
        QCOMPARE(devices[0].isActive, true);
        QCOMPARE(devices[1].name, QStringLiteral("Speaker"));
        QCOMPARE(devices[1].isActive, false);
        QCOMPARE(devices[1].volumePercent, -1);   // volume_percent: null → -1
        QCOMPARE(devices[0].supportsVolume, true);
        QCOMPARE(devices[1].supportsVolume, false);
        // The volume is known but cannot be changed (that is what a real phone answered: "Cannot control device volume")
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
        // The old "tracks" field and the new "items" field must both work.
        const QJsonObject oldStyle{ { "name", "A" }, { "tracks", QJsonObject{ { "total", 12 } } } };
        const QJsonObject newStyle{ { "name", "B" }, { "items", QJsonObject{ { "total", 7 } } } };
        QCOMPARE(Playlist::fromJson(oldStyle).trackCount, 12);
        QCOMPARE(Playlist::fromJson(newStyle).trackCount, 7);
    }

    // Search: four sections, nulls are skipped, an album has artists, a date and a track count.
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

    // Album tracks come without an "album" field: the passed album is filled in.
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
        // An empty object: everything at defaults, no crashes.
        const PlaybackState s = PlaybackState::fromJson({});
        QCOMPARE(s.isPlaying, false);
        QVERIFY(!s.track.has_value());
        QCOMPARE(s.repeat, QStringLiteral("off"));
    }
};

QTEST_GUILESS_MAIN(TestModels)
#include "test_models.moc"
