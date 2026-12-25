// Program entry point.
// Here we only "assemble" the parts: the application, the island and the tray icon.
// All the logic lives in separate classes (see docs/ARCHITECTURE.md).

#include <QApplication>
#include <QClipboard>
#include <QCommandLineParser>
#include <QDesktopServices>
#include <QNetworkAccessManager>
#include <QPainter>
#include <QSettings>
#include <QStandardPaths>

#include <malloc.h>

#include "core/Autostart.h"
#include "core/CoverLoader.h"
#include "core/LegacyMigration.h"
#include "core/Settings.h"
#include "core/SingleInstance.h"
#include "core/TokenStore.h"
#include "core/UnixSignals.h"
#include "island/Island.h"
#include "platform/MprisService.h"
#include "platform/TopBarController.h"
#include "player/PlayerController.h"
#include "spotify/SpotifyApi.h"
#include "spotify/SpotifyAuth.h"
#include "tray/TrayIcon.h"

// Keyring check: write a test value, read it back, compare, delete.
// Run: ./build/surplay --test-keychain
// Warning: overwrites the saved refresh token (you will have to log in again after the test).
static int runKeychainTest(QApplication &app)
{
    qInfo() << "Persistent storage (QtKeychain):" << (TokenStore::isPersistent() ? "yes" : "no");

    const QString testValue = QStringLiteral("test-token-123");
    TokenStore store;
    int result = EXIT_FAILURE;

    // Chain: save → saved → load → loaded → clear → cleared → exit.
    QObject::connect(&store, &TokenStore::saved, &store, [&] { store.load(); });
    QObject::connect(&store, &TokenStore::loaded, &store, [&](const QString &token) {
        const bool ok = (token == testValue);
        qInfo() << "Read back:" << (ok ? "matches ✔" : "does NOT match ✘");
        result = ok ? EXIT_SUCCESS : EXIT_FAILURE;
        store.clear();
    });
    QObject::connect(&store, &TokenStore::cleared, &app, [&] {
        qInfo() << "Test entry deleted";
        app.exit(result);
    });
    QObject::connect(&store, &TokenStore::failed, &app, [&](const QString &error) {
        qWarning() << "Keyring error:" << error;
        app.exit(EXIT_FAILURE);
    });

    store.save(testValue);
    return app.exec();   // the event loop is needed because the keyring answers asynchronously
}

// Creates the application without the GTK theme plugin. On GNOME Qt would load the whole GTK
// library to copy its colours and dialogs (about 7 MB); we draw everything ourselves and have no
// dialogs. Qt picks the theme by XDG_CURRENT_DESKTOP, so hide the variable while it starts and
// then put it back: the browser opened for the login needs it.
static std::unique_ptr<QApplication> createApplication(int &argc, char **argv)
{
    const QByteArray desktop = qgetenv("XDG_CURRENT_DESKTOP");
    const bool hide = desktop.contains("GNOME") && !qEnvironmentVariableIsSet("QT_QPA_PLATFORMTHEME");
    if (hide)
        qputenv("XDG_CURRENT_DESKTOP", "none");
    auto app = std::make_unique<QApplication>(argc, argv);
    if (hide)
        qputenv("XDG_CURRENT_DESKTOP", desktop);
    return app;
}

// Fake data for --demo: shows the island without logging in and without the network.
static IslandState demoState()
{
    IslandState s;
    s.hasPlayback = s.isPlaying = true;
    s.trackId = QStringLiteral("demo");
    s.title = QStringLiteral("Demo Track");
    s.artists = QStringLiteral("First Artist, Second Artist");
    s.deviceName = QStringLiteral("Laptop");
    s.durationMs = 213000;
    s.progressMs = 45000;
    s.volume = 60;
    s.like = IslandState::Like::No;
    s.queue = { { QStringLiteral("Second Demo Track"), QStringLiteral("Third Artist") },
                { QStringLiteral("A Slow Song"), QStringLiteral("First Artist") },
                { QStringLiteral("Last One"), QStringLiteral("Someone Else") } };
    s.devices = { { QStringLiteral("1"), QStringLiteral("Laptop"), true },
                  { QStringLiteral("2"), QStringLiteral("Phone"), false } };
    return s;
}

// A picture in the place of a real cover.
static QImage demoCover(QColor from, QColor to)
{
    QImage cover(300, 300, QImage::Format_RGB32);
    QPainter p(&cover);
    QLinearGradient sky(0, 0, 300, 300);
    sky.setColorAt(0, from);
    sky.setColorAt(1, to);
    p.fillRect(cover.rect(), sky);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 200));
    p.drawEllipse(QPointF(200, 110), 45, 45);
    p.setBrush(QColor(0, 0, 0, 110));
    p.drawEllipse(QPointF(90, 330), 190, 120);
    return cover;
}

// --demo: the island with fake data that reacts to the buttons.
static int runDemo(QApplication &app, bool calm)
{
    app.setApplicationName("surplay-demo");   // do not touch the real settings
    TopBarController place;
    Island island(place);
    IslandState state = demoState();
    const auto edit = [&](auto change) {
        return [&, change] {
            state.progressMs = island.progressMs();
            change();
            island.setState(state);
        };
    };
    const auto skip = [&] {
        const bool second = state.trackId != QLatin1String("demo");
        state.trackId = second ? QStringLiteral("demo") : QStringLiteral("demo2");
        state.title = second ? QStringLiteral("Demo Track")
                             : QStringLiteral("Second Demo Track With a Really Long Title That Does Not Fit");
        state.progressMs = 0;
        island.setState(state);
        island.setCover(second ? demoCover("#ff7a3c", "#7a1fd0") : demoCover("#1fc8b4", "#143a8c"));
    };
    QObject::connect(&island, &Island::playPauseRequested, &island, edit([&] { state.isPlaying = !state.isPlaying; }));
    QObject::connect(&island, &Island::shuffleRequested, &island, edit([&] { state.shuffle = !state.shuffle; }));
    QObject::connect(&island, &Island::likeRequested, &island, edit([&] {
        state.like = state.like == IslandState::Like::Yes ? IslandState::Like::No : IslandState::Like::Yes;
    }));
    QObject::connect(&island, &Island::sleepRequested, &island, [&](int mode) {
        state.sleepMode = mode;
        state.sleepAt = QDateTime::currentDateTime().addSecs(mode * 60);
        edit([] {})();
    });
    QObject::connect(&island, &Island::volumeRequested, &island, [&](int volume) { state.volume = volume; });
    QObject::connect(&island, &Island::nextRequested, &island, skip);
    QObject::connect(&island, &Island::previousRequested, &island, skip);
    island.setCalm(calm);
    island.show();
    island.setCover(demoCover("#ff7a3c", "#7a1fd0"));
    island.setState(state);
    return app.exec();
}

int main(int argc, char *argv[])
{
    // The program used to be called audio_player: move its settings to the new folder
    // before anything reads QSettings (see LegacyMigration.h).
    migrateLegacyFiles();

    // By default every thread gets its own heap, and those are rarely given back to the system.
    mallopt(M_ARENA_MAX, 2);

    // GNOME on Wayland does not let programs place windows where they want, but the island has to
    // sit where the user put it. So on GNOME we run through XWayland (the xcb platform).
    // To undo: QT_QPA_PLATFORM=wayland surplay (the island then goes wherever GNOME puts it).
    if (TopBarController::shouldUseXWayland())
        qputenv("QT_QPA_PLATFORM", "xcb");

    // QApplication (not QGuiApplication): QSystemTrayIcon and the island come from Widgets.
    const std::unique_ptr<QApplication> app = createApplication(argc, argv);
    app->setApplicationName("surplay");           // → ~/.config/surplay/ for QSettings
    app->setApplicationDisplayName("Surplay");
    app->setOrganizationName("surplay");
    app->setApplicationVersion("0.2.0");
    app->setQuitOnLastWindowClosed(false);        // the program lives in the tray

    QCommandLineParser parser;
    parser.setApplicationDescription("Floating Spotify island");
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption clientIdOption(
        "client-id", "Save the Spotify app Client ID to the settings.", "id");
    const QCommandLineOption testKeychainOption(
        "test-keychain", "Check saving to the system keyring and exit.");
    const QCommandLineOption demoOption(
        "demo", "Show the island with fake data: no login, no network (for development).");
    parser.addOptions({ clientIdOption, testKeychainOption, demoOption });
    const QList<QCommandLineOption> commandOptions = {
        { "play-pause", "Tell the running copy to pause or play." },
        { "next", "Tell the running copy to skip to the next track." },
        { "previous", "Tell the running copy to go to the previous track." },
        { "like", "Tell the running copy to like the current track (or remove the like)." },
        { "toggle", "Tell the running copy to tuck the island away or bring it back." },
    };
    parser.addOptions(commandOptions);
    parser.process(*app);   // for --help / --version it prints the text and exits the program itself

    // Ctrl+C / SIGTERM → graceful exit.
    UnixSignals unixSignals;
    QObject::connect(&unixSignals, &UnixSignals::quitRequested, app.get(), [](int signalNumber) {
        qInfo() << "Received signal" << signalNumber << "- exiting (press Ctrl+C again to exit immediately)";
        QCoreApplication::quit();
    });

    if (parser.isSet(demoOption))
        return runDemo(*app, qEnvironmentVariableIsSet("SURPLAY_CALM"));

    // surplay --next and so on: pass the command to the running copy. Meant for keyboard shortcuts.
    for (const QCommandLineOption &option : commandOptions) {
        if (!parser.isSet(option))
            continue;
        if (SingleInstance::send(option.names().constFirst().toLatin1()))
            return EXIT_SUCCESS;
        qWarning() << "Surplay is not running";
        return EXIT_FAILURE;
    }

    // Settings is created after setOrganizationName/setApplicationName: the file path depends on them.
    Settings settings;
    if (parser.isSet(clientIdOption)) {
        settings.setClientId(parser.value(clientIdOption));
        qInfo() << "Client ID saved to" << settings.filePath();
    }
    if (parser.isSet(testKeychainOption))
        return runKeychainTest(*app);

    // Only one copy: if the program is already running, bring its island into view and exit.
    SingleInstance singleInstance;
    if (!singleInstance.claim()) {
        qInfo() << "The program is already running, showing its island";
        return EXIT_SUCCESS;
    }
    if (!settings.hasClientId()) {
        qInfo().noquote() << QStringLiteral(
            "Client ID is not set. Create an app at https://developer.spotify.com/dashboard "
            "(Redirect URI: %1) and run:\n  surplay --client-id <your id>")
            .arg(settings.redirectUri());
    }

    // One network manager for everything: each one has its own thread, connections and caches.
    QNetworkAccessManager network;
    TokenStore tokenStore;
    SpotifyAuth auth(settings, tokenStore, network);
    SpotifyApi api(auth, network);         // HTTP requests to the Web API (takes the token from auth)
    PlayerController player(api, auth);    // the "remote": what is playing, commands
    CoverLoader coverLoader(network);
    TopBarController place;                // where the island is on the screen
    Island island(place);
    TrayIcon tray;
    MprisService mpris(player);            // the GNOME menu and media keys

    // --- Player → island and tray ---
    const auto updatePlayer = [&] {
        IslandState s;
        s.hasPlayback = player.hasPlayback();
        s.isPlaying = player.isPlaying();
        s.trackId = player.trackUri();
        s.title = player.title();
        s.artists = player.artists();
        s.deviceName = player.deviceName();
        s.durationMs = player.durationMs();
        s.progressMs = player.progressMs();
        s.volume = player.volume();
        s.shuffle = player.shuffle();
        s.repeatMode = player.repeatMode();
        if (const std::optional<bool> liked = player.liked())
            s.like = *liked ? IslandState::Like::Yes : IslandState::Like::No;
        s.sleepMode = player.sleepMode();
        s.sleepAt = player.sleepAt();
        for (const spotify::Track &t : player.queue())
            s.queue.append({ t.name, t.artistNames() });
        for (const spotify::Device &d : player.devices())
            s.devices.append({ d.id, d.name, d.isActive });
        island.setState(s);
        tray.setNowPlaying(s.title, s.artists, s.isPlaying);
        coverLoader.load(player.coverUrl(), Island::coverSizePx());
    };
    QObject::connect(&player, &PlayerController::stateChanged, &island, updatePlayer);
    QObject::connect(&player, &PlayerController::devicesChanged, &island, updatePlayer);
    QObject::connect(&coverLoader, &CoverLoader::loaded, &island, &Island::setCover);

    // Errors: in the island, or as a notification when the island is not on screen.
    const auto showError = [&](const QString &text) {
        if (text.isEmpty() || (island.isVisible() && island.view() != Island::View::Line))
            island.showMessage(text);
        else
            tray.showMessage(QStringLiteral("Surplay"), text);
    };
    QObject::connect(&player, &PlayerController::errorStringChanged, &island,
                     [&] { showError(player.errorString()); });
    QObject::connect(&auth, &SpotifyAuth::errorStringChanged, &island,
                     [&] { showError(auth.errorString()); });

    // --- Island and tray → player ---
    QObject::connect(&island, &Island::playPauseRequested, &player, &PlayerController::togglePlay);
    QObject::connect(&island, &Island::nextRequested, &player, &PlayerController::next);
    QObject::connect(&island, &Island::previousRequested, &player, &PlayerController::previous);
    QObject::connect(&island, &Island::shuffleRequested, &player, &PlayerController::toggleShuffle);
    QObject::connect(&island, &Island::repeatRequested, &player, &PlayerController::cycleRepeat);
    QObject::connect(&island, &Island::seekRequested, &player, &PlayerController::seek);
    QObject::connect(&island, &Island::volumeRequested, &player, &PlayerController::setVolume);
    QObject::connect(&island, &Island::deviceRequested, &player, &PlayerController::transferTo);
    QObject::connect(&island, &Island::likeRequested, &player, &PlayerController::toggleLike);
    static_assert(Island::kSleepAtTrackEnd == PlayerController::kSleepAtTrackEnd);
    QObject::connect(&island, &Island::sleepRequested, &player, &PlayerController::setSleep);
    QObject::connect(&island, &Island::queueNeeded, &player, &PlayerController::refreshQueue);
    QObject::connect(&player, &PlayerController::trackChanged, &island, [&] {
        if (island.isQueueOpen())
            player.refreshQueue();
    });
    const auto trackLink = [&] {
        return QStringLiteral("https://open.spotify.com/track/") + player.trackUri().section(QLatin1Char(':'), -1);
    };
    QObject::connect(&island, &Island::openRequested, &island, [&] {
        // The Spotify app if it is installed, otherwise the web player.
        const bool hasApp = !QStandardPaths::findExecutable(QStringLiteral("spotify")).isEmpty();
        const QString uri = player.trackUri();
        if (uri.isEmpty())
            QDesktopServices::openUrl(QUrl(hasApp ? QStringLiteral("spotify:") : QStringLiteral("https://open.spotify.com")));
        else
            QDesktopServices::openUrl(QUrl(hasApp ? uri : trackLink()));
    });
    QObject::connect(&tray, &TrayIcon::copyLinkRequested, &player,
                     [&] { QGuiApplication::clipboard()->setText(trackLink()); });
    QObject::connect(&island, &Island::devicesNeeded, &player, &PlayerController::refreshDevices);
    QObject::connect(&tray, &TrayIcon::previousRequested, &player, &PlayerController::previous);
    QObject::connect(&tray, &TrayIcon::playPauseRequested, &player, &PlayerController::togglePlay);
    QObject::connect(&tray, &TrayIcon::nextRequested, &player, &PlayerController::next);
    QObject::connect(&mpris, &MprisService::officialChanged, &player, &PlayerController::refreshSoon);

    // The less of the island is visible, the less often Spotify is asked.
    const auto updateAttention = [&] {
        using Attention = PlayerController::Attention;
        player.setAttention(!place.isEnabled() || island.view() == Island::View::Line ? Attention::Hidden
                            : island.view() == Island::View::Full ? Attention::Focused
                                                                  : Attention::Glance);
    };
    QObject::connect(&island, &Island::viewChanged, &player, updateAttention);

    // --- Login ---
    const auto updateLogin = [&] {
        const auto state = auth.state();
        tray.setLoggedIn(state == SpotifyAuth::State::LoggedIn);
        island.setLoginPrompt(state == SpotifyAuth::State::LoggedOut ? QStringLiteral("Click to log in to Spotify")
                              : state == SpotifyAuth::State::LoggingIn && !auth.isRestoring()
                                  ? QStringLiteral("Continue in the browser…")
                                  : QString());
    };
    QObject::connect(&auth, &SpotifyAuth::stateChanged, &island, updateLogin);
    QObject::connect(&island, &Island::loginRequested, &auth, &SpotifyAuth::login);
    QObject::connect(&tray, &TrayIcon::loginRequested, &auth, &SpotifyAuth::login);
    QObject::connect(&tray, &TrayIcon::logoutRequested, &auth, &SpotifyAuth::logout);

    // --- Showing the island ---
    const auto updateEnabled = [&] {
        tray.setIslandChecked(place.isEnabled());
        island.setVisible(place.isEnabled());
        updateAttention();
    };
    QObject::connect(&place, &TopBarController::enabledChanged, &island, updateEnabled);
    QObject::connect(&tray, &TrayIcon::islandToggled, &place, &TopBarController::setEnabled);
    // Launching the program again, a click on the tray icon, "Raise" in the GNOME menu.
    const auto reveal = [&] {
        place.setEnabled(true);
        place.setHidden(false);
        island.raise();
    };
    QObject::connect(&singleInstance, &SingleInstance::commandReceived, &island, [&](const QByteArray &command) {
        if (command == "play-pause")
            player.togglePlay();
        else if (command == "next")
            player.next();
        else if (command == "previous")
            player.previous();
        else if (command == "like")
            player.toggleLike();
        else if (command == "toggle" && place.isEnabled() && !place.isHidden())
            place.setHidden(true);
        else
            reveal();
    });
    QObject::connect(&tray, &TrayIcon::activateRequested, &island, reveal);
    QObject::connect(&mpris, &MprisService::raiseRequested, &island, reveal);

    const auto setCalm = [&](bool calm) {
        QSettings().setValue(QStringLiteral("island/calm"), calm);
        island.setCalm(calm);
    };
    const bool calm = QSettings().value(QStringLiteral("island/calm"), false).toBool();
    island.setCalm(calm);
    tray.setCalmChecked(calm);
    QObject::connect(&tray, &TrayIcon::calmToggled, &island, setCalm);
    tray.setAutostartChecked(autostart::isEnabled());
    QObject::connect(&tray, &TrayIcon::autostartToggled, &tray, [&](bool enabled) {
        if (!autostart::setEnabled(enabled))
            showError(QStringLiteral("Could not change the autostart setting"));
        tray.setAutostartChecked(autostart::isEnabled());
    });

    QObject::connect(&tray, &TrayIcon::quitRequested, app.get(), &QApplication::quit);
    QObject::connect(&mpris, &MprisService::quitRequested, app.get(), &QApplication::quit);

    // If we logged in before, quietly restore the session from the token in the keyring.
    auth.restoreSession();
    updateLogin();
    updateEnabled();
    tray.show();

    // From here on the program only reacts to events (clicks, network, timers).
    return app->exec();
}
