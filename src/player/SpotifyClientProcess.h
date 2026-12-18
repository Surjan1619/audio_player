#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QtQml/qqmlregistration.h>

// Официальный клиент Spotify как «динамик» в фоне.
//
// Запасной путь, когда librespot не работает (Spotify не выдаёт ему ключи для вашего аккаунта):
// наша программа сама запускает установленный Spotify (/usr/bin/spotify), а PlayerController
// переносит на него воспроизведение. Звук играет официальный клиент — это полностью в рамках
// правил Spotify. Управляете вы только нашей программой.
//
// Цена: официальный клиент — это встроенный Chromium, 300–600 МБ памяти.
//
// Поведение:
//   • Spotify уже запущен вами — ничего не запускаем и при выходе не закрываем;
//   • запустили мы — при выходе из нашей программы закрываем его (чтобы не висел зря);
//   • окно: флаг --minimized на Linux не работает (так написано в справке Spotify), поэтому,
//     если установлен xdotool (`sudo apt install xdotool`), сворачиваем окно им. Spotify работает
//     через XWayland, а там сворачивать чужие окна можно; в «чистом» Wayland — нельзя.
//   • закрыли окно Spotify сами — не перезапускаем: значит, так и хотели.
class SpotifyClientProcess : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Создаётся в main.cpp")

    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool startedByUs READ startedByUs NOTIFY stateChanged)

public:
    enum class State {
        NotInstalled,   // spotify не найден
        Stopped,
        Running,        // процесс работает (наш или запущенный вами)
    };
    Q_ENUM(State)

    explicit SpotifyClientProcess(QObject *parent = nullptr);
    ~SpotifyClientProcess() override;

    State state() const { return m_state; }
    bool startedByUs() const { return m_startedByUs; }

    // Имя устройства, под которым официальный клиент виден в Spotify Connect (имя компьютера).
    static QString deviceName();

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();   // закрывает Spotify, только если его запустили мы

signals:
    void stateChanged();

private:
    static bool isAlreadyRunning();   // ищем процесс «spotify» этого пользователя в /proc
    void minimizeWindow();
    void setState(State state);

    QProcess m_process;
    QString m_executable;
    State m_state = State::Stopped;
    bool m_startedByUs = false;
};
