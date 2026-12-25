// The whole chain "login → polling → commands" against a fake Spotify on this computer.
// No internet, no browser and no keyring (the test is built without QtKeychain, so TokenStore
// keeps the token in memory).

#include "core/Settings.h"
#include "core/TokenStore.h"
#include "player/PlayerController.h"
#include "spotify/SpotifyApi.h"
#include "spotify/SpotifyAuth.h"

#include <QDesktopServices>
#include <QFile>
#include <QGuiApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSettings>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QUrlQuery>

// Answers HTTP requests from a table and remembers them.
class FakeSpotify : public QTcpServer
{
public:
    struct Answer { int status = 204; QByteArray body; };
    QHash<QString, Answer> answers;   // "GET /v1/me/player" → answer
    QStringList requests;             // with the query
    QByteArray lastBody;

    FakeSpotify()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                const QByteArray data = socket->property("data").toByteArray() + socket->readAll();
                socket->setProperty("data", data);
                const qsizetype end = data.indexOf("\r\n\r\n");
                if (end < 0)
                    return;
                const QByteArray head = data.left(end).toLower();
                const qsizetype at = head.indexOf("content-length:");
                const int length = at < 0 ? 0 : head.mid(at + 15, head.indexOf('\r', at) - at - 15).trimmed().toInt();
                if (data.size() < end + 4 + length)
                    return;
                const QList<QByteArray> first = data.left(data.indexOf('\r')).split(' ');
                const QString request = first[0] + ' ' + first[1];
                requests.append(request);
                if (length > 0)
                    lastBody = data.mid(end + 4);
                const Answer a = answers.value(request.section('?', 0, 0));
                socket->write("HTTP/1.1 " + QByteArray::number(a.status) + " X\r\nConnection: close\r\n"
                              "Retry-After: 3600\r\nContent-Type: application/json\r\nContent-Length: "
                              + QByteArray::number(a.body.size()) + "\r\n\r\n" + a.body);
                socket->disconnectFromHost();
            });
        });
    }
    int count(const QString &prefix) const
    {
        return int(std::count_if(requests.begin(), requests.end(),
                                 [&](const QString &r) { return r.startsWith(prefix); }));
    }
};

// Sends everything addressed to Spotify to the fake one.
class RedirectingNetwork : public QNetworkAccessManager
{
public:
    quint16 port = 0;

protected:
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &original, QIODevice *data) override
    {
        QNetworkRequest request(original);
        QUrl url = request.url();
        url.setScheme("http");
        url.setHost("127.0.0.1");
        url.setPort(port);
        request.setUrl(url);
        return QNetworkAccessManager::createRequest(op, request, data);
    }
};

class TestSession : public QObject
{
    Q_OBJECT

    struct World {
        FakeSpotify server;
        RedirectingNetwork network;
        Settings settings;
        TokenStore store;
        SpotifyAuth auth{ settings, store, network };
        SpotifyApi api{ auth, network };
        PlayerController player{ api, auth };
        World() { network.port = server.serverPort(); }
    };
    std::unique_ptr<World> w;
    const QString kTrack = "spotify%3Atrack%3A4uLU6hMCjMI75M1A2tKUQC";

    static QByteArray file(const QString &name)
    {
        QFile f(QStringLiteral(TEST_DATA_DIR "/") + name);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    void logIn()
    {
        w->server.answers["POST /api/token"] = { 200, R"({"access_token":"a","refresh_token":"r","token_type":"Bearer","expires_in":3600})" };
        w->server.answers["GET /v1/me/player"] = { 200, file("player.json") };
        w->server.answers["GET /v1/me/library/contains"] = { 200, "[true]" };
        w->auth.login();
        QTRY_COMPARE(w->auth.state(), SpotifyAuth::State::LoggedIn);
    }

public slots:
    // Plays the browser: the user pressed "Allow", and Spotify sends them back with a code.
    void browser(const QUrl &url)
    {
        const QUrlQuery query(url);
        QUrl back(query.queryItemValue("redirect_uri", QUrl::FullyDecoded));
        back.setQuery("code=c&state=" + query.queryItemValue("state"));
        auto *plain = new QNetworkAccessManager(this);
        plain->get(QNetworkRequest(back));
    }

private slots:
    void init()
    {
        QCoreApplication::setOrganizationName("surplay-test");
        QCoreApplication::setApplicationName("surplay-session-test");
        QTcpServer free;
        QVERIFY(free.listen(QHostAddress::LocalHost));
        QSettings s;
        s.setValue("spotify/client_id", "test");
        s.setValue("spotify/redirect_port", free.serverPort());
        s.sync();
        free.close();
        QDesktopServices::setUrlHandler("https", this, "browser");
        w = std::make_unique<World>();
    }
    void cleanup()
    {
        w.reset();
        QSettings().clear();
    }

    void loginShowsTheTrack()
    {
        logIn();
        QTRY_COMPARE(w->player.title(), QString("Test Song"));
        QVERIFY(w->player.isPlaying());
        QCOMPARE(w->player.volume(), 64);
        QTRY_COMPARE(w->player.liked(), std::optional(true));
        // Nothing extra: no profile, no device list, no playlists.
        QCOMPARE(w->server.requests, QStringList({ "POST /api/token", "GET /v1/me/player",
                                                   "GET /v1/me/library/contains?uris=" + kTrack }));
        w->auth.logout();
        QVERIFY(!w->player.hasPlayback());
    }

    void commands()
    {
        logIn();
        QTRY_VERIFY(w->player.hasPlayback());
        w->player.togglePlay();
        QVERIFY(!w->player.isPlaying());   // at once, before the answer
        QTRY_COMPARE(w->server.count("PUT /v1/me/player/pause"), 1);

        for (int i = 0; i < 5; ++i)        // a turn of the wheel: only the last value is sent
            w->player.changeVolumeBy(5);
        QTRY_COMPARE(w->server.count("PUT /v1/me/player/volume"), 1);
        QVERIFY(w->server.requests.contains("PUT /v1/me/player/volume?volume_percent=89"));

        w->server.answers["GET /v1/me/player/devices"] = { 200, file("devices.json") };
        w->player.refreshDevices();
        QTRY_COMPARE(w->player.devices().size(), 3);
    }

    void likeAndQueue()
    {
        logIn();
        QTRY_COMPARE(w->player.liked(), std::optional(true));
        w->player.toggleLike();
        QCOMPARE(w->player.liked(), std::optional(false));
        QTRY_VERIFY(w->server.requests.contains("DELETE /v1/me/library?uris=" + kTrack));
        // An old login without the permission: the heart goes back and says what to do.
        w->server.answers["PUT /v1/me/library"] = { 403, R"({"error":{"status":403,"message":"Insufficient client scope"}})" };
        w->player.toggleLike();
        QTRY_VERIFY(w->player.errorString().contains("log out and in"));
        QCOMPARE(w->player.liked(), std::optional(false));

        w->server.answers["GET /v1/me/player/queue"] = { 200, R"({"queue":[{"type":"track","name":"Second","artists":[{"name":"B"}]},{"type":"episode","name":"Podcast"}]})" };
        w->player.refreshQueue();
        QTRY_COMPARE(w->player.queue().size(), 1);
        QCOMPARE(w->player.queue()[0].name, QString("Second"));
    }

    void sleepAtTheEndOfTheTrack()
    {
        logIn();
        QTRY_VERIFY(w->player.hasPlayback());
        w->player.setSleep(PlayerController::kSleepAtTrackEnd);
        QTest::qWait(200);
        QCOMPARE(w->server.count("PUT /v1/me/player/pause"), 0);
        QByteArray nearTheEnd = file("player.json");
        nearTheEnd.replace("45210", QByteArray::number(w->player.durationMs() - 1500));
        w->server.answers["GET /v1/me/player"] = { 200, nearTheEnd };
        w->player.refresh();
        QTRY_COMPARE_WITH_TIMEOUT(w->server.count("PUT /v1/me/player/pause"), 1, 3000);
        QCOMPARE(w->player.sleepMode(), 0);

        w->player.setSleep(15);
        QVERIFY(w->player.sleepAt() > QDateTime::currentDateTime().addSecs(14 * 60));
        w->player.setSleep(0);
        QVERIFY(!w->player.sleepAt().isValid());
    }

    // Nothing is playing: "play" wakes up the first available device.
    void playWithoutActiveDevice()
    {
        logIn();
        QTRY_VERIFY(w->player.hasPlayback());
        w->server.answers["GET /v1/me/player"] = {};
        w->player.refresh();
        QTRY_VERIFY(!w->player.hasPlayback());
        w->server.answers["GET /v1/me/player/devices"] = { 200, file("devices.json") };
        w->player.play();
        QTRY_COMPARE(w->server.requests.count("PUT /v1/me/player"), 1);
    }

    // 429: after the first refusal nothing more is sent.
    void rateLimitStopsRequests()
    {
        logIn();
        QTRY_VERIFY(w->player.hasPlayback());
        w->server.answers["GET /v1/me/player"] = { 429, {} };
        w->player.refresh();
        QTRY_VERIFY(w->player.errorString().contains("wait until"));
        const auto sent = w->server.requests.size();
        w->player.refresh();
        w->player.next();
        QTest::qWait(500);
        QCOMPARE(w->server.requests.size(), sent);
    }

    void restoresSessionQuietly()
    {
        w->store.save("r");
        w->server.answers["POST /api/token"] = { 200, R"({"access_token":"a","token_type":"Bearer","expires_in":3600})" };
        w->auth.restoreSession();
        QVERIFY(w->auth.isRestoring());
        QTRY_COMPARE(w->auth.state(), SpotifyAuth::State::LoggedIn);
        QVERIFY(!w->auth.isRestoring());
        // An old login may lack newer permissions: asking for them here would make Spotify refuse.
        QVERIFY(w->server.lastBody.contains("grant_type=refresh_token"));
        QVERIFY(!w->server.lastBody.contains("scope"));
    }

    // No network at startup must not log the user out.
    void networkFailureKeepsTheToken()
    {
        w->store.save("r");
        w->server.close();
        w->auth.restoreSession();
        QTRY_VERIFY(!w->auth.errorString().isEmpty());
        QCOMPARE(w->auth.state(), SpotifyAuth::State::LoggingIn);
        QVERIFY(w->auth.isRestoring());
        QSignalSpy loaded(&w->store, &TokenStore::loaded);
        w->store.load();
        QTRY_COMPARE(loaded.size(), 1);
        QCOMPARE(loaded[0][0].toString(), QString("r"));
    }

    void revokedTokenAsksToLogIn()
    {
        w->store.save("r");
        w->server.answers["POST /api/token"] = { 400, R"({"error":"invalid_grant","error_description":"Refresh token revoked"})" };
        w->auth.restoreSession();
        QTRY_COMPARE(w->auth.state(), SpotifyAuth::State::LoggedOut);
        QVERIFY(w->auth.errorString().contains("log in again"));
    }

    void neverLoggedIn()
    {
        w->auth.restoreSession();
        QTRY_COMPARE(w->auth.state(), SpotifyAuth::State::LoggedOut);
        QVERIFY(!w->auth.isRestoring());
    }
};

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    TestSession test;
    return QTest::qExec(&test, argc, argv);
}
#include "test_session.moc"
