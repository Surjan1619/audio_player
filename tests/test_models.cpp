// Юнит-тесты для src/spotify/Models.cpp.
//
// Идея: берём настоящий по форме ответ Spotify (сохранён в tests/data/), разбираем
// нашим кодом и проверяем, что поля заполнились правильно. Если Spotify поменяет формат
// или мы сломаем парсер — тест покажет, где именно.
//
// Qt Test: каждый private slot класса — отдельный тест. QCOMPARE(факт, ожидание).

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
        qFatal("Не открыть файл с тестовыми данными: %s", qPrintable(file.fileName()));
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
