// Точка входа программы.
// Здесь мы только «собираем» части вместе: приложение, QML-окно и иконку в трее.
// Вся логика будет жить в отдельных классах (см. docs/ARCHITECTURE.md).

#include <QApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

#include "tray/TrayIcon.h"

int main(int argc, char *argv[])
{
    // QApplication (а не QGuiApplication), потому что QSystemTrayIcon и QMenu — из модуля Widgets.
    QApplication app(argc, argv);
    app.setApplicationName("audio_player");      // → ~/.config/audio_player/ для QSettings
    app.setApplicationDisplayName("Audio Player");
    app.setOrganizationName("audio_player");

    // Не выходить, когда закрыли последнее окно: программа продолжает жить в трее.
    app.setQuitOnLastWindowClosed(false);

    // Движок QML: читает Main.qml и создаёт из него окно.
    QQmlApplicationEngine engine;

    // Если QML не загрузился (ошибка в файле) — завершаемся с кодом ошибки, а не висим без окна.
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, [] { QCoreApplication::exit(EXIT_FAILURE); },
                     Qt::QueuedConnection);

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

    // Запускаем цикл событий: дальше программа только реагирует на события (клики, сеть, таймеры).
    return app.exec();
}
