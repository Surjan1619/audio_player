// Program entry point.
// Here we only "assemble" the parts: the application, the QML window and the tray icon.
// All the logic lives in separate classes (see docs/ARCHITECTURE.md).

#include <QApplication>
#include <QCommandLineParser>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QTimer>

#include "core/CachingNetworkFactory.h"
#include "core/FrameMonitor.h"
#include "core/LegacyMigration.h"
#include "core/Settings.h"
#include "core/SingleInstance.h"
#include "core/UnixSignals.h"
#include "core/TokenStore.h"
#include "library/LibraryController.h"
#include "library/SearchController.h"
#include "player/LibrespotProcess.h"
#include "player/PlayerController.h"
#include "platform/MprisService.h"
#include "platform/TopBarController.h"
#include "player/SpotifyClientProcess.h"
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

int main(int argc, char *argv[])
{
    // The program used to be called audio_player: move its settings and cache to the new
    // folders before anything reads QSettings (see LegacyMigration.h).
    migrateLegacyFiles();

    // The "Basic" Qt Quick Controls style: it can be fully restyled (custom sliders, buttons).
    // The system style (Fusion etc.) ignores some settings. A variable you set yourself is left alone.
    if (!qEnvironmentVariableIsSet("QT_QUICK_CONTROLS_STYLE"))
        qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");

    // GNOME on Wayland does not let programs place windows where they want, but the "island" bar
    // has to sit at the top centre. So on GNOME we run through XWayland (the xcb platform).
    // Qt picks the platform when QApplication is created, so this is decided before that.
    // To undo: QT_QPA_PLATFORM=wayland ./build/surplay (the bar then goes wherever GNOME puts it).
    if (TopBarController::shouldUseXWayland())
        qputenv("QT_QPA_PLATFORM", "xcb");

    // QApplication (not QGuiApplication), because QSystemTrayIcon and QMenu come from the Widgets module.
    QApplication app(argc, argv);
    app.setApplicationName("surplay");           // → ~/.config/surplay/ for QSettings
    app.setApplicationDisplayName("Surplay");
    app.setOrganizationName("surplay");
    app.setApplicationVersion("0.1.0");

    // XWayland holds back the frames of a window that is not visible (covered by other windows, minimized):
    // the presentation confirmation arrives once a second. With vsync Qt waits for it, and while it
    // waits the GUI thread of the whole program is blocked, so the top bar freezes together with the
    // main window. The stutter detector showed main window frames of exactly 1000 ms.
    // Without vsync (swapInterval 0) a frame does not wait: Qt paces the animations itself at the screen
    // refresh rate (measured: the same ~100 fps, ~4 % of one core). There is no tearing: GNOME
    // composites XWayland windows into its frame anyway. On plain X11 without a compositor this is not OK,
    // so only XWayland inside a Wayland session. Restore vsync: SURPLAY_VSYNC=1.
    if (QGuiApplication::platformName() == QLatin1String("xcb")
        && qgetenv("XDG_SESSION_TYPE") == "wayland"
        && !qEnvironmentVariableIntValue("SURPLAY_VSYNC")) {
        QSurfaceFormat format = QSurfaceFormat::defaultFormat();
        format.setSwapInterval(0);
        QSurfaceFormat::setDefaultFormat(format);
    }

    // Command-line arguments: ./build/surplay --help
    QCommandLineParser parser;
    parser.setApplicationDescription("Personal Spotify client");
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption clientIdOption(
        "client-id", "Save the Spotify app Client ID to the settings.", "id");
    const QCommandLineOption testKeychainOption(
        "test-keychain", "Check saving to the system keyring and exit.");
    const QCommandLineOption enableLibrespotOption(
        "enable-librespot", "Re-enable built-in audio (librespot) if it was disabled.");
    parser.addOption(clientIdOption);
    parser.addOption(testKeychainOption);
    parser.addOption(enableLibrespotOption);
    // For development: save the window as a PNG after 10 seconds and exit (handy for checking the design).
    const QCommandLineOption screenshotOption(
        "screenshot", "Save a screenshot of the window to <file> after 10 seconds and exit.", "file");
    const QCommandLineOption screenshotPageOption(
        "screenshot-page", "Which page to open for the screenshot: home, library, playlist, liked, status, search:<query>, search-album:<query>, topbar-expanded, topbar-devices, topbar-peek.",
        "page", "home");
    parser.addOption(screenshotOption);
    parser.addOption(screenshotPageOption);
    const QCommandLineOption newInstanceOption(
        "new-instance", "Start another copy even if the program is already running (for debugging).");
    parser.addOption(newInstanceOption);
    // For debugging smoothness: the bar expands/collapses by itself every 0.7 s.
    const QCommandLineOption barCycleOption("debug-bar-cycle", "Debug: keep toggling the top bar.");
    parser.addOption(barCycleOption);
    const QCommandLineOption debugFramesOption(
        "debug-frames", "Debug: print animation stutters to the terminal (same as SURPLAY_DEBUG_FRAMES=1).");
    parser.addOption(debugFramesOption);
    parser.process(app);   // for --help / --version it prints the text and exits the program itself

    // Settings is created after setOrganizationName/setApplicationName: the file path depends on them.
    Settings settings;
    if (parser.isSet(clientIdOption)) {
        settings.setClientId(parser.value(clientIdOption));
        qInfo() << "Client ID saved to" << settings.filePath();
    }

    if (parser.isSet(testKeychainOption))
        return runKeychainTest(app);

    // Only one copy: if the program is already running, show its window and exit.
    // Screenshots (--screenshot) and --new-instance are exceptions: they must run next to the main copy.
    SingleInstance singleInstance;
    if (!parser.isSet(screenshotOption) && !parser.isSet(newInstanceOption) && !singleInstance.claim()) {
        qInfo() << "The program is already running, showing its window";
        return EXIT_SUCCESS;
    }

    // Ctrl+C / SIGTERM → graceful exit: the destructors close the Spotify we started.
    UnixSignals unixSignals;
    QObject::connect(&unixSignals, &UnixSignals::quitRequested, &app, [](int signalNumber) {
        qInfo() << "Received signal" << signalNumber << "- exiting (press Ctrl+C again to exit immediately)";
        QCoreApplication::quit();
    });

    if (parser.isSet(enableLibrespotOption)) {
        LibrespotProcess::setEnabledInSettings(true);
        qInfo() << "Built-in audio (librespot) re-enabled";
    }

    if (settings.hasClientId()) {
        qInfo() << "Client ID is set, redirect URI:" << settings.redirectUri();
    } else {
        qInfo().noquote() << QStringLiteral(
            "Client ID is not set. Create an app at https://developer.spotify.com/dashboard "
            "(Redirect URI: %1) and run:\n  ./build/surplay --client-id <your id>")
            .arg(settings.redirectUri());
    }

    // Do not quit when the last window is closed: the program keeps living in the tray.
    app.setQuitOnLastWindowClosed(false);

    // Token storage and Spotify login.
    // Created BEFORE the QML engine: C++ objects are destroyed in reverse order, and the QML window must
    // disappear before the auth object it refers to.
    TokenStore tokenStore;
    SpotifyAuth auth(settings, tokenStore);
    SpotifyApi api(auth);                  // HTTP requests to the Web API (takes the token from auth)
    PlayerController player(api, auth);    // the "remote" for the UI: what is playing, devices
    // Where the audio on this computer comes from (in order of preference):
    //   1) librespot: lightweight (~30 MB), if installed and not disabled;
    //   2) the official Spotify in the background: heavier (300–600 MB), but always works;
    //   3) nothing: then the program is just a remote for a phone/speaker.
    LibrespotProcess librespot;
    SpotifyClientProcess spotifyClient;

    const auto librespotUsable = [&] {
        const auto st = librespot.state();
        return st != LibrespotProcess::State::NotInstalled && st != LibrespotProcess::State::Disabled
               && st != LibrespotProcess::State::Failed;
    };
    const auto useOfficialClient = [&] {
        if (spotifyClient.state() == SpotifyClientProcess::State::NotInstalled) {
            player.setPreferredDeviceName({});
            return;
        }
        spotifyClient.start();
        player.setPreferredDeviceName(SpotifyClientProcess::deviceName());
    };

    // The speaker is started after logging in to Spotify and stopped on logout.
    QObject::connect(&auth, &SpotifyAuth::stateChanged, &player, [&] {
        if (auth.state() == SpotifyAuth::State::LoggedIn) {
            if (librespotUsable()) {
                librespot.start();
                player.setPreferredDeviceName(librespot.deviceName());
            } else {
                useOfficialClient();
            }
        } else if (auth.state() == SpotifyAuth::State::LoggedOut) {
            librespot.stop();
            spotifyClient.stop();
        }
    });
    // librespot broke or was disabled (e.g. Spotify did not give it keys): switch
    // to the official client if we are logged in.
    QObject::connect(&librespot, &LibrespotProcess::stateChanged, &player, [&] {
        if (!librespotUsable() && auth.state() == SpotifyAuth::State::LoggedIn)
            useOfficialClient();
    });

    // Library: playlists, "Liked Songs", tracks of the open playlist (stage 6).
    LibraryController library(api, auth, player);
    SearchController search(api, auth, player, library);   // the "Search" page
    CachingNetworkFactory coverCache;
    TopBarController topBar;   // the "island" bar at the top of the screen

    // The QML engine: reads Main.qml and creates the window from it.
    QQmlApplicationEngine engine;

    // Covers (Image { source: "https://…" }) go through the disk cache ~/.cache/surplay/surplay/covers.
    // The engine does not take ownership of the factory, so it must outlive the engine: it is declared before it.
    engine.setNetworkAccessManagerFactory(&coverCache);

    // If QML failed to load (an error in a file), exit with an error code instead of hanging without a window.
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, [] { QCoreApplication::exit(EXIT_FAILURE); },
                     Qt::QueuedConnection);

    // Pass the initial values of the window properties to QML (declared in Main.qml as `required property`).
    // Simple values (clientIdSet etc.) do not change at runtime. Objects (auth, player,
    // library…) are live: QML subscribes to their signals, and the window updates itself.
    engine.setInitialProperties({
        { "clientIdSet", settings.hasClientId() },
        { "keyringAvailable", TokenStore::isPersistent() },
        { "redirectUri", settings.redirectUri() },
        { "auth", QVariant::fromValue(&auth) },
        { "player", QVariant::fromValue(&player) },
        { "library", QVariant::fromValue(&library) },
        { "search", QVariant::fromValue(&search) },
        { "topBar", QVariant::fromValue(&topBar) },
        { "librespot", QVariant::fromValue(&librespot) },
        { "spotifyClient", QVariant::fromValue(&spotifyClient) },
    });

    engine.loadFromModule("Surplay", "Main");
    if (engine.rootObjects().isEmpty())
        return EXIT_FAILURE;

    // The root object of Main.qml is the window (ApplicationWindow inherits QQuickWindow).
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window)
        return EXIT_FAILURE;

    // The tray icon. It knows nothing about the window, it only emits signals,
    // and what to do with them is decided here. That keeps the classes independent.
    TrayIcon tray;
    const auto showWindow = [window] {
        window->showNormal();   // also clears the "minimized" state
        window->raise();
        window->requestActivate();
    };
    QObject::connect(&tray, &TrayIcon::toggleWindowRequested, window, [window, showWindow] {
        if (window->isVisible())
            window->hide();
        else
            showWindow();
    });
    // Launching the program again raises the window that is already open.
    QObject::connect(&singleInstance, &SingleInstance::activationRequested, window, showWindow);

    // MPRIS: the player in the GNOME menu and media keys (when the official Spotify does not do it itself).
    // Test copies (--screenshot) do not register, so they do not interfere with the main one.
    std::unique_ptr<MprisService> mpris;
    if (!parser.isSet(screenshotOption)) {
        mpris = std::make_unique<MprisService>(player);
        QObject::connect(mpris.get(), &MprisService::raiseRequested, window, showWindow);
        QObject::connect(mpris.get(), &MprisService::quitRequested, &app, &QApplication::quit);
    }
    QObject::connect(&tray, &TrayIcon::quitRequested, &app, &QApplication::quit);
    // The "Top bar" check mark in the tray ↔ the topBar.enabled setting.
    tray.setTopBarChecked(topBar.isEnabled());
    QObject::connect(&tray, &TrayIcon::topBarToggled, &topBar, &TopBarController::setEnabled);
    QObject::connect(&topBar, &TopBarController::enabledChanged, &tray,
                     [&] { tray.setTopBarChecked(topBar.isEnabled()); });
    // What is playing → tray tooltip and menu; menu buttons → player commands.
    const auto updateTray = [&] { tray.setNowPlaying(player.title(), player.artists(), player.isPlaying()); };
    QObject::connect(&player, &PlayerController::stateChanged, &tray, updateTray);
    QObject::connect(&tray, &TrayIcon::previousRequested, &player, &PlayerController::previous);
    QObject::connect(&tray, &TrayIcon::playPauseRequested, &player, &PlayerController::togglePlay);
    QObject::connect(&tray, &TrayIcon::nextRequested, &player, &PlayerController::next);
    tray.show();

    // If we logged in before, quietly restore the session from the refresh token in the keyring.
    auth.restoreSession();

    // Stutter detector: --debug-frames or SURPLAY_DEBUG_FRAMES=1.
    if (parser.isSet(debugFramesOption) || qEnvironmentVariableIsSet("SURPLAY_DEBUG_FRAMES")) {
        auto *monitor = new FrameMonitor(window, &app);
        monitor->watch(window, QStringLiteral("main window"));
        for (QWindow *w : QGuiApplication::topLevelWindows())
            if (auto *quick = qobject_cast<QQuickWindow *>(w); quick && quick != window)
                monitor->watch(quick, QStringLiteral("top bar"));
    }

    if (parser.isSet(barCycleOption)) {
        auto *cycle = new QTimer(&app);
        QObject::connect(cycle, &QTimer::timeout, window, [window] {
            for (QWindow *w : QGuiApplication::topLevelWindows())
                if (w != window && w->property("expanded").isValid())
                    w->setProperty("expanded", !w->property("expanded").toBool());
        });
        cycle->start(700);
    }

    if (parser.isSet(screenshotOption)) {
        const QString file = parser.value(screenshotOption);
        const QString page = parser.value(screenshotPageOption);
        // After 4 s (login and playlists loaded) open the page, after 10 s take the screenshot.
        QTimer::singleShot(4000, window, [window, page, &search] {
            // search:<query>: the search page with results;
            // search-album:<query>: the same, and after 3 s open the first album found.
            if (page.startsWith(QLatin1String("search"))) {
                QMetaObject::invokeMethod(window, "navigate", Q_ARG(QVariant, QStringLiteral("search")));
                search.setQuery(page.section(QLatin1Char(':'), 1));
                search.searchNow();
                if (page.startsWith(QLatin1String("search-album")))
                    QTimer::singleShot(3000, window, [window, &search] {
                        search.openAlbum(0);
                        QMetaObject::invokeMethod(window, "showCollection");
                    });
                return;
            }
            if (page == QLatin1String("playlist"))
                QMetaObject::invokeMethod(window, "openPlaylist", Q_ARG(QVariant, 0));
            else if (page == QLatin1String("liked"))
                QMetaObject::invokeMethod(window, "openLiked");
            else if (page.startsWith(QLatin1String("topbar-"))) {
                // Views of the "island" bar:
                //   topbar-expanded: expanded, as on mouse hover;
                //   topbar-devices:  expanded with the device list open;
                //   topbar-peek:     the "Now playing" notification.
                for (QWindow *w : QGuiApplication::topLevelWindows()) {
                    if (w == window || !w->property("expanded").isValid())
                        continue;
                    if (page == QLatin1String("topbar-peek")) {
                        // The notification hides itself after 3 s, so turn it on right before the screenshot.
                        QTimer::singleShot(4500, w, [w] { w->setProperty("peeking", true); });
                    } else {
                        w->setProperty("expanded", true);
                        if (page == QLatin1String("topbar-devices"))
                            w->setProperty("devicesOpen", true);
                    }
                }
            } else if (page != QLatin1String("home") && page != QLatin1String("topbar"))
                QMetaObject::invokeMethod(window, "navigate", Q_ARG(QVariant, page));
        });
        QTimer::singleShot(10000, window, [window, file] {
            // grabWindow renders our window into an image itself, which works under Wayland too.
            const bool ok = window->grabWindow().save(file);
            qInfo() << (ok ? "Screenshot saved:" : "Could not save the screenshot:") << file;
            // The other visible windows (the top bar) go to files with a suffix: shot-topbar.png.
            for (QWindow *w : QGuiApplication::topLevelWindows()) {
                auto *quick = qobject_cast<QQuickWindow *>(w);
                if (!quick || quick == window || !quick->isVisible())
                    continue;
                QString extra = file;
                extra.insert(extra.lastIndexOf('.'), QStringLiteral("-topbar"));
                quick->grabWindow().save(extra);
                qInfo() << "Top bar screenshot:" << extra << "position" << quick->position();
            }
            QCoreApplication::quit();
        });
    }

    // Start the event loop: from here on the program only reacts to events (clicks, network, timers).
    return app.exec();
}
