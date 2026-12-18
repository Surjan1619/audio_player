#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// Свой «динамик» Spotify Connect на этом компьютере.
//
// Spotify Web API сам звук не отдаёт — он только командует устройствами. Чтобы программа
// играла музыку без телефона и без официального клиента, мы запускаем рядом librespot —
// open-source клиент Spotify Connect (Rust). Он появляется в списке устройств под именем
// «Audio Player (…)», а PlayerController переносит воспроизведение на него.
//
// librespot — отдельный ПРОЦЕСС (не поток): мы запускаем его через QProcess, читаем его вывод,
// перезапускаем при падении и останавливаем при выходе из программы.
//
// Вход librespot в аккаунт — его СОБСТВЕННЫЙ, не наш токен:
//   • первый запуск: librespot сам открывает браузер (флаг --enable-oauth), вы один раз жмёте
//     «Принять»; он сохраняет свои учётные данные в ~/.cache/audio_player/audio_player/librespot/credentials.json;
//   • дальше входит сам по этому файлу, браузер не нужен.
// Почему не наш токен: Spotify пускает учётные данные из токена стороннего приложения только
// в часть сервисов, а подключение к Spotify Connect отклоняет с INVALID_CREDENTIALS.
//
// Ограничения: нужен Premium; librespot неофициальный и может временно ломаться,
// когда Spotify меняет протокол (см. docs/ARCHITECTURE.md → «Звук»).
//
// Известная проблема (librespot issue #1649): некоторым аккаунтам, чаще новым, Spotify отказывает
// в ключах расшифровки аудио («error audio key 0 1»). Тогда каждый трек не загружается и librespot
// перескакивает к следующему без конца. Мы это распознаём: останавливаем librespot, запоминаем
// в настройках, что он выключен, и программа работает как пульт для других устройств.
// Включить снова: ./build/audio_player --enable-librespot
class LibrespotProcess : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Создаётся в main.cpp")

    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY stateChanged)
    Q_PROPERTY(QString deviceName READ deviceName CONSTANT)

public:
    enum class State {
        NotInstalled,   // librespot не найден
        Stopped,
        Starting,       // процесс запущен, ждём входа (возможно — подтверждения в браузере)
        Running,        // вошёл и готов играть
        Failed,         // несколько падений подряд — сдались
        Disabled,       // выключен: Spotify не выдаёт этому аккаунту ключи расшифровки (см. ниже)
    };
    Q_ENUM(State)

    explicit LibrespotProcess(QObject *parent = nullptr);
    ~LibrespotProcess() override;

    State state() const { return m_state; }
    QString errorString() const { return m_errorString; }
    QString deviceName() const;

    // Путь к librespot: PATH или ~/.cargo/bin (туда ставит `cargo install`). Пусто — не найден.
    static QString findExecutable();

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();

    // Включён ли librespot в настройках (выключается сам при отказе в ключах).
    static bool isEnabledInSettings();
    static void setEnabledInSettings(bool enabled);

signals:
    void stateChanged();

private:
    void launch();
    void onOutput();
    void onFinished(int exitCode, QProcess::ExitStatus status);
    void setState(State state, const QString &message = {});
    QString cacheDir() const;
    QString credentialsFile() const;

    QProcess m_process;
    QTimer m_restartTimer;
    QElapsedTimer m_uptime;      // сколько проработал текущий запуск
    QString m_executable;
    State m_state = State::Stopped;
    QString m_errorString;
    QByteArray m_outputBuffer;   // вывод приходит кусками — собираем до конца строки
    int m_failures = 0;          // падений подряд (для паузы перед перезапуском)
    bool m_badCredentials = false;   // Spotify отклонил сохранённый вход — удалить и войти заново
    int m_audioKeyErrors = 0;        // отказов в ключе расшифровки за текущий запуск
    bool m_stopping = false;     // мы сами остановили процесс — не перезапускать
};
