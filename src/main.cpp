// Точка входа программы.
// Здесь мы только «собираем» части вместе: приложение, QML-окно и иконку в трее.
// Вся логика будет жить в отдельных классах (см. docs/ARCHITECTURE.md).

#include <QApplication>
#include <QCommandLineParser>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

#include "core/Settings.h"
#include "core/TokenStore.h"
#include "player/LibrespotProcess.h"
#include "player/PlayerController.h"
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
    // QApplication (а не QGuiApplication), потому что QSystemTrayIcon и QMenu — из модуля Widgets.
    QApplication app(argc, argv);
    app.setApplicationName("audio_player");      // → ~/.config/audio_player/ для QSettings
    app.setApplicationDisplayName("Audio Player");
    app.setOrganizationName("audio_player");
    app.setApplicationVersion("0.1.0");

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
    parser.process(app);   // при --help / --version печатает текст и сам завершает программу

    // Settings создаём после setOrganizationName/setApplicationName — от них зависит путь к файлу.
    Settings settings;
    if (parser.isSet(clientIdOption)) {
        settings.setClientId(parser.value(clientIdOption));
        qInfo() << "Client ID сохранён в" << settings.filePath();
    }

    if (parser.isSet(testKeychainOption))
        return runKeychainTest(app);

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
    LibrespotProcess librespot;      // свой динамик Spotify Connect на этом компьютере

    // librespot запускаем после входа в Spotify и останавливаем при выходе из аккаунта.
    // Если он не установлен — просто работаем как пульт для других устройств.
    QObject::connect(&auth, &SpotifyAuth::stateChanged, &librespot, [&] {
        if (auth.state() == SpotifyAuth::State::LoggedIn) {
            librespot.start();
            if (librespot.state() == LibrespotProcess::State::Starting)
                player.setPreferredDeviceName(librespot.deviceName());
        } else if (auth.state() == SpotifyAuth::State::LoggedOut) {
            librespot.stop();
        }
    });
    // librespot сломался или выключился — больше не выбираем его устройство для ▶.
    QObject::connect(&librespot, &LibrespotProcess::stateChanged, &player, [&] {
        const auto st = librespot.state();
        if (st == LibrespotProcess::State::Disabled || st == LibrespotProcess::State::Failed)
            player.setPreferredDeviceName({});
    });
    if (librespot.state() == LibrespotProcess::State::NotInstalled)
        qInfo() << "librespot не найден — звук только через другие устройства Spotify (см. TODO, этап 5)";

    // Движок QML: читает Main.qml и создаёт из него окно.
    QQmlApplicationEngine engine;

    // Если QML не загрузился (ошибка в файле) — завершаемся с кодом ошибки, а не висим без окна.
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, [] { QCoreApplication::exit(EXIT_FAILURE); },
                     Qt::QueuedConnection);

    // Передаём в QML начальные значения свойств окна (они объявлены в Main.qml как `required property`).
    // Это самый простой способ отдать данные из C++ в QML. На этапе 6 перейдём на объекты с сигналами,
    // чтобы окно обновлялось само, когда данные меняются.
    //
    // Исключение — auth: это живой объект. QML подписывается на его сигналы (stateChanged и т.д.),
    // поэтому надпись «Вы вошли как …» появится сама, когда придёт ответ от Spotify.
    engine.setInitialProperties({
        { "clientIdSet", settings.hasClientId() },
        { "keyringAvailable", TokenStore::isPersistent() },
        { "redirectUri", settings.redirectUri() },
        { "auth", QVariant::fromValue(&auth) },
        { "player", QVariant::fromValue(&player) },
        { "librespot", QVariant::fromValue(&librespot) },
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
    QObject::connect(&tray, &TrayIcon::toggleWindowRequested, window, [window] {
        if (window->isVisible()) {
            window->hide();
        } else {
            window->show();
            window->raise();
            window->requestActivate();
        }
    });
    QObject::connect(&tray, &TrayIcon::quitRequested, &app, &QApplication::quit);
    tray.show();

    // Если уже входили раньше — тихо восстановить сессию по refresh-токену из keyring.
    auth.restoreSession();

    // Запускаем цикл событий: дальше программа только реагирует на события (клики, сеть, таймеры).
    return app.exec();
}
