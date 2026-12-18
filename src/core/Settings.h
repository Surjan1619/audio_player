#pragma once

#include <QSettings>
#include <QString>

// Application settings. Stored in ~/.config/audio_player/audio_player.conf (a plain INI file).
// Only NON-secret values go here: client_id, port, theme and so on.
// Tokens must never go here: any program running as your user can read this file.
// Tokens are kept by TokenStore (the system keyring).
class Settings
{
public:
    Settings() = default;

    // Client ID of the app from the Spotify Developer Dashboard.
    // The SPOTIFY_CLIENT_ID environment variable takes priority over the file, handy for debugging.
    QString clientId() const;
    void setClientId(const QString &id);
    bool hasClientId() const { return !clientId().isEmpty(); }

    // Port of the local server for the OAuth redirect: http://127.0.0.1:<port>/callback
    // Must match the Redirect URI in the app settings on developer.spotify.com.
    int redirectPort() const;
    QString redirectUri() const;

    // Path to the settings file, to show the user where it is.
    QString filePath() const { return m_settings.fileName(); }

private:
    // QSettings without arguments takes its name from QCoreApplication::organizationName/applicationName,
    // so Settings must be created AFTER they are set in main().
    // mutable because reading from QSettings is formally not const, though for us it is just a read.
    mutable QSettings m_settings;
};
