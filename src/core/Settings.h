#pragma once

#include <QSettings>
#include <QString>

// Настройки программы. Хранятся в ~/.config/audio_player/audio_player.conf (обычный INI-файл).
// Сюда — только НЕсекретное: client_id, порт, тема и т.п.
// Токены сюда класть нельзя: файл читается любой программой под твоим пользователем.
// Для токенов есть TokenStore (системный keyring).
class Settings
{
public:
    Settings() = default;

    // Client ID приложения из Spotify Developer Dashboard.
    // Переменная окружения SPOTIFY_CLIENT_ID важнее файла — удобно для отладки.
    QString clientId() const;
    void setClientId(const QString &id);
    bool hasClientId() const { return !clientId().isEmpty(); }

    // Порт локального сервера для OAuth redirect: http://127.0.0.1:<порт>/callback
    // Должен совпадать с Redirect URI в настройках приложения на developer.spotify.com.
    int redirectPort() const;
    QString redirectUri() const;

    // Путь к файлу настроек — чтобы показать пользователю, где он лежит.
    QString filePath() const { return m_settings.fileName(); }

private:
    // QSettings без аргументов берёт имя из QCoreApplication::organizationName/applicationName,
    // поэтому Settings нужно создавать ПОСЛЕ того, как они заданы в main().
    // mutable — потому что чтение у QSettings формально не const, а для нас это просто чтение.
    mutable QSettings m_settings;
};
