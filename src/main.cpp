// Точка входа программы.
// Здесь мы только «собираем» части вместе: приложение, QML-окно и иконку в трее.
// Вся логика будет жить в отдельных классах (см. docs/ARCHITECTURE.md).

#include <QApplication>
#include <QCommandLineParser>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QTimer>

#include "core/CachingNetworkFactory.h"
#include "core/FrameMonitor.h"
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

// Проверка keyring: записать тестовое значение, прочитать, сравнить, удалить.
// Запуск: ./build/audio_player --test-keychain
// Внимание: перезаписывает сохранённый refresh-токен (после теста придётся войти заново).
static int runKeychainTest(QApplication &app)
{
    qInfo() << "Постоянное хранилище (QtKeychain):" << (TokenStore::isPersistent() ? "да" : "нет");

    const QString testValue = QStringLiteral("test-token-123");
    TokenStore store;
    int result = EXIT_FAILURE;

    // Цепочка: save → saved → load → loaded → clear → cleared → выход.
    QObject::connect(&store, &TokenStore::saved, &store, [&] { store.load(); });
    QObject::connect(&store, &TokenStore::loaded, &store, [&](const QString &token) {
        const bool ok = (token == testValue);
        qInfo() << "Прочитано обратно:" << (ok ? "совпадает ✔" : "НЕ совпадает ✘");
        result = ok ? EXIT_SUCCESS : EXIT_FAILURE;
        store.clear();
    });
    QObject::connect(&store, &TokenStore::cleared, &app, [&] {
        qInfo() << "Тестовая запись удалена";
        app.exit(result);
    });
    QObject::connect(&store, &TokenStore::failed, &app, [&](const QString &error) {
        qWarning() << "Ошибка keyring:" << error;
        app.exit(EXIT_FAILURE);
    });

    store.save(testValue);
    return app.exec();   // цикл событий нужен, потому что keyring отвечает асинхронно
}

int main(int argc, char *argv[])
{
    // Стиль Qt Quick Controls «Basic»: его можно полностью перерисовать (свои слайдеры, кнопки).
    // Системный стиль (Fusion и т.п.) часть настроек игнорирует. Переменную, заданную вами, не трогаем.
    if (!qEnvironmentVariableIsSet("QT_QUICK_CONTROLS_STYLE"))
        qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");

    // GNOME на Wayland не даёт программам ставить окна в нужное место, а панели-«острову»
    // нужно стоять вверху по центру. Поэтому в GNOME работаем через XWayland (платформа xcb).
    // Платформу Qt выбирает при создании QApplication, так что решаем это до него.
    // Отменить: QT_QPA_PLATFORM=wayland ./build/audio_player (панель тогда встанет, куда решит GNOME).
    if (TopBarController::shouldUseXWayland())
        qputenv("QT_QPA_PLATFORM", "xcb");

    // QApplication (а не QGuiApplication), потому что QSystemTrayIcon и QMenu — из модуля Widgets.
    QApplication app(argc, argv);
    app.setApplicationName("audio_player");      // → ~/.config/audio_player/ для QSettings
    app.setApplicationDisplayName("Audio Player");
    app.setOrganizationName("audio_player");
    app.setApplicationVersion("0.1.0");

    // XWayland придерживает кадры окна, которого не видно (закрыто другими окнами, свёрнуто):
    // подтверждение вывода приходит раз в секунду. С vsync Qt ждёт это подтверждение, а пока
    // ждёт — стоит основной поток всей программы, и вместе с главным окном замирает панель
    // вверху. Датчик рывков показывал кадры главного окна ровно по 1000 мс.
    // Без ожидания vsync (swapInterval 0) кадр не ждёт: темп анимаций Qt держит сам, по частоте
    // экрана (замер: те же ~100 кадров/с, ~4 % одного ядра). Разрывов картинки нет — XWayland-окна
    // всё равно собирает в кадр GNOME. В «чистом» X11 без композитора так нельзя, поэтому только
    // XWayland внутри Wayland-сессии. Вернуть vsync: AUDIO_PLAYER_VSYNC=1.
    if (QGuiApplication::platformName() == QLatin1String("xcb")
        && qgetenv("XDG_SESSION_TYPE") == "wayland"
        && !qEnvironmentVariableIntValue("AUDIO_PLAYER_VSYNC")) {
        QSurfaceFormat format = QSurfaceFormat::defaultFormat();
        format.setSwapInterval(0);
        QSurfaceFormat::setDefaultFormat(format);
    }

    // Аргументы командной строки: ./build/audio_player --help
    QCommandLineParser parser;
    parser.setApplicationDescription("Личный клиент Spotify");
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption clientIdOption(
        "client-id", "Сохранить Client ID приложения Spotify в настройки.", "id");
    const QCommandLineOption testKeychainOption(
        "test-keychain", "Проверить сохранение в системный keyring и выйти.");
    const QCommandLineOption enableLibrespotOption(
        "enable-librespot", "Снова включить свой звук (librespot), если он был выключен.");
    parser.addOption(clientIdOption);
    parser.addOption(testKeychainOption);
    parser.addOption(enableLibrespotOption);
    // Для разработки: снять окно в PNG через 10 секунд и выйти (удобно проверять дизайн).
    const QCommandLineOption screenshotOption(
        "screenshot", "Сохранить снимок окна в <file> через 10 секунд и выйти.", "file");
    const QCommandLineOption screenshotPageOption(
        "screenshot-page", "Какую страницу открыть для снимка: home, library, playlist, liked, status, search:<запрос>, search-album:<запрос>, topbar-expanded, topbar-devices, topbar-peek.",
        "page", "home");
    parser.addOption(screenshotOption);
    parser.addOption(screenshotPageOption);
    const QCommandLineOption newInstanceOption(
        "new-instance", "Запустить ещё одну копию, даже если программа уже работает (для отладки).");
    parser.addOption(newInstanceOption);
    // Для отладки плавности: панель сама раскрывается/сворачивается каждые 0,7 с.
    const QCommandLineOption barCycleOption("debug-bar-cycle", "Отладка: качать панель вверху.");
    parser.addOption(barCycleOption);
    const QCommandLineOption debugFramesOption(
        "debug-frames", "Отладка: писать в терминал рывки анимаций (то же: AUDIO_PLAYER_DEBUG_FRAMES=1).");
    parser.addOption(debugFramesOption);
    parser.process(app);   // при --help / --version печатает текст и сам завершает программу

    // Settings создаём после setOrganizationName/setApplicationName — от них зависит путь к файлу.
    Settings settings;
    if (parser.isSet(clientIdOption)) {
        settings.setClientId(parser.value(clientIdOption));
        qInfo() << "Client ID сохранён в" << settings.filePath();
    }

    if (parser.isSet(testKeychainOption))
        return runKeychainTest(app);

    // Только одна копия: если программа уже работает — показываем её окно и выходим.
    // Снимки (--screenshot) и --new-instance — исключения: им нужно работать рядом с основной копией.
    SingleInstance singleInstance;
    if (!parser.isSet(screenshotOption) && !parser.isSet(newInstanceOption) && !singleInstance.claim()) {
        qInfo() << "Программа уже запущена — показываем её окно";
        return EXIT_SUCCESS;
    }

    // Ctrl+C / SIGTERM → штатный выход: деструкторы закроют Spotify, который мы запускали.
    UnixSignals unixSignals;
    QObject::connect(&unixSignals, &UnixSignals::quitRequested, &app, [](int signalNumber) {
        qInfo() << "Получен сигнал" << signalNumber << "— завершаемся (повторный Ctrl+C — сразу)";
        QCoreApplication::quit();
    });

    if (parser.isSet(enableLibrespotOption)) {
        LibrespotProcess::setEnabledInSettings(true);
        qInfo() << "Свой звук (librespot) снова включён";
    }

    if (settings.hasClientId()) {
        qInfo() << "Client ID задан, redirect URI:" << settings.redirectUri();
    } else {
        qInfo().noquote() << QStringLiteral(
            "Client ID не задан. Создай приложение на https://developer.spotify.com/dashboard "
            "(Redirect URI: %1) и запусти:\n  ./build/audio_player --client-id <твой id>")
            .arg(settings.redirectUri());
    }

    // Не выходить, когда закрыли последнее окно: программа продолжает жить в трее.
    app.setQuitOnLastWindowClosed(false);

    // Хранилище токенов и вход в Spotify.
    // Создаём ДО движка QML: объекты в C++ удаляются в обратном порядке, и QML-окно должно
    // исчезнуть раньше, чем объект auth, на который оно ссылается.
    TokenStore tokenStore;
    SpotifyAuth auth(settings, tokenStore);
    SpotifyApi api(auth);                  // HTTP-запросы к Web API (берёт токен у auth)
    PlayerController player(api, auth);    // «пульт» для UI: что играет, устройства
    // Откуда берётся звук на этом компьютере (по порядку предпочтения):
    //   1) librespot — лёгкий (~30 МБ), если установлен и не выключен;
    //   2) официальный Spotify в фоне — тяжелее (300–600 МБ), но работает всегда;
    //   3) ничего — тогда программа просто пульт для телефона/колонки.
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

    // Динамик запускаем после входа в Spotify и останавливаем при выходе из аккаунта.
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
    // librespot сломался или выключился (например, Spotify не выдал ключи) — переходим
    // на официальный клиент, если вошли в аккаунт.
    QObject::connect(&librespot, &LibrespotProcess::stateChanged, &player, [&] {
        if (!librespotUsable() && auth.state() == SpotifyAuth::State::LoggedIn)
            useOfficialClient();
    });

    // Библиотека: плейлисты, «Любимые треки», треки открытого плейлиста (этап 6).
    LibraryController library(api, auth, player);
    SearchController search(api, auth, player, library);   // страница «Поиск»
    CachingNetworkFactory coverCache;
    TopBarController topBar;   // панель-«остров» вверху экрана

    // Движок QML: читает Main.qml и создаёт из него окно.
    QQmlApplicationEngine engine;

    // Обложки (Image { source: "https://…" }) — через дисковый кэш ~/.cache/audio_player/audio_player/covers.
    // Движок не забирает фабрику себе, поэтому она должна жить дольше движка — объявлена до него.
    engine.setNetworkAccessManagerFactory(&coverCache);

    // Если QML не загрузился (ошибка в файле) — завершаемся с кодом ошибки, а не висим без окна.
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, [] { QCoreApplication::exit(EXIT_FAILURE); },
                     Qt::QueuedConnection);

    // Передаём в QML начальные значения свойств окна (они объявлены в Main.qml как `required property`).
    // Простые значения (clientIdSet и т.п.) не меняются во время работы. Объекты (auth, player,
    // library…) — живые: QML подписывается на их сигналы, и окно обновляется само.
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

    engine.loadFromModule("AudioPlayer", "Main");
    if (engine.rootObjects().isEmpty())
        return EXIT_FAILURE;

    // Корневой объект Main.qml — это окно (ApplicationWindow наследует QQuickWindow).
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window)
        return EXIT_FAILURE;

    // Иконка в трее. Она ничего не знает об окне — только испускает сигналы,
    // а что с ними делать, решаем здесь. Так классы остаются независимыми.
    TrayIcon tray;
    const auto showWindow = [window] {
        window->showNormal();   // снимает и «свёрнутое» состояние
        window->raise();
        window->requestActivate();
    };
    QObject::connect(&tray, &TrayIcon::toggleWindowRequested, window, [window, showWindow] {
        if (window->isVisible())
            window->hide();
        else
            showWindow();
    });
    // Повторный запуск программы поднимает уже открытое окно.
    QObject::connect(&singleInstance, &SingleInstance::activationRequested, window, showWindow);

    // MPRIS: плеер в меню GNOME и медиаклавиши (когда официальный Spotify не делает этого сам).
    // В тестовых копиях (--screenshot) не регистрируемся, чтобы не мешать основной.
    std::unique_ptr<MprisService> mpris;
    if (!parser.isSet(screenshotOption)) {
        mpris = std::make_unique<MprisService>(player);
        QObject::connect(mpris.get(), &MprisService::raiseRequested, window, showWindow);
        QObject::connect(mpris.get(), &MprisService::quitRequested, &app, &QApplication::quit);
    }
    QObject::connect(&tray, &TrayIcon::quitRequested, &app, &QApplication::quit);
    // Галочка «Панель вверху экрана» в трее ↔ настройка topBar.enabled.
    tray.setTopBarChecked(topBar.isEnabled());
    QObject::connect(&tray, &TrayIcon::topBarToggled, &topBar, &TopBarController::setEnabled);
    QObject::connect(&topBar, &TopBarController::enabledChanged, &tray,
                     [&] { tray.setTopBarChecked(topBar.isEnabled()); });
    // Что играет → подсказка и меню трея; кнопки меню → команды плеера.
    const auto updateTray = [&] { tray.setNowPlaying(player.title(), player.artists(), player.isPlaying()); };
    QObject::connect(&player, &PlayerController::stateChanged, &tray, updateTray);
    QObject::connect(&tray, &TrayIcon::previousRequested, &player, &PlayerController::previous);
    QObject::connect(&tray, &TrayIcon::playPauseRequested, &player, &PlayerController::togglePlay);
    QObject::connect(&tray, &TrayIcon::nextRequested, &player, &PlayerController::next);
    tray.show();

    // Если уже входили раньше — тихо восстановить сессию по refresh-токену из keyring.
    auth.restoreSession();

    // Датчик рывков: --debug-frames или AUDIO_PLAYER_DEBUG_FRAMES=1.
    if (parser.isSet(debugFramesOption) || qEnvironmentVariableIsSet("AUDIO_PLAYER_DEBUG_FRAMES")) {
        auto *monitor = new FrameMonitor(window, &app);
        monitor->watch(window, QStringLiteral("главное окно"));
        for (QWindow *w : QGuiApplication::topLevelWindows())
            if (auto *quick = qobject_cast<QQuickWindow *>(w); quick && quick != window)
                monitor->watch(quick, QStringLiteral("панель"));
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
        // Через 4 с (вход и плейлисты загрузились) открываем страницу, через 10 с — снимок.
        QTimer::singleShot(4000, window, [window, page, &search] {
            // search:<запрос> — страница поиска с результатами;
            // search-album:<запрос> — то же, а через 3 с открыть первый найденный альбом.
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
                // Виды панели-«острова»:
                //   topbar-expanded — раскрыта, как при наведении мыши;
                //   topbar-devices  — раскрыта и открыт список устройств;
                //   topbar-peek     — уведомление «Сейчас играет».
                for (QWindow *w : QGuiApplication::topLevelWindows()) {
                    if (w == window || !w->property("expanded").isValid())
                        continue;
                    if (page == QLatin1String("topbar-peek")) {
                        // Уведомление само прячется через 3 с — включаем его прямо перед снимком.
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
            // grabWindow рисует наше окно в картинку сам — работает и под Wayland.
            const bool ok = window->grabWindow().save(file);
            qInfo() << (ok ? "Снимок сохранён:" : "Не удалось сохранить снимок:") << file;
            // Остальные видимые окна (панель вверху) — в файлы с суффиксом: shot-topbar.png.
            for (QWindow *w : QGuiApplication::topLevelWindows()) {
                auto *quick = qobject_cast<QQuickWindow *>(w);
                if (!quick || quick == window || !quick->isVisible())
                    continue;
                QString extra = file;
                extra.insert(extra.lastIndexOf('.'), QStringLiteral("-topbar"));
                quick->grabWindow().save(extra);
                qInfo() << "Снимок панели:" << extra << "позиция" << quick->position();
            }
            QCoreApplication::quit();
        });
    }

    // Запускаем цикл событий: дальше программа только реагирует на события (клики, сеть, таймеры).
    return app.exec();
}
