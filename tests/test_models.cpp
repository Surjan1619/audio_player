// Unit tests for src/spotify/Models.cpp.
//
// The idea: take a Spotify response of the real shape (saved in tests/data/), parse it
// with our code and check that the fields are filled correctly. If Spotify changes the format
// or we break the parser, the test shows exactly where.
//
// Qt Test: every private slot of the class is a separate test. QCOMPARE(actual, expected).

#include "spotify/Models.h"

#include <QFile>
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
        // Not the largest: 300 px is enough for the island and takes four times less memory
        QCOMPARE(s.track->album.imageUrl, QUrl("https://i.scdn.co/image/medium300"));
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
