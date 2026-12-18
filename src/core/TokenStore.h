#pragma once

#include <QObject>
#include <QString>

// Storage for the Spotify refresh token.
//
// A refresh token is effectively the password to your Spotify account (it can be used to get
// new access tokens indefinitely). That is why it is kept in the system keyring
// (on GNOME: "Passwords and Keys" / gnome-keyring), which encrypts the data and is unlocked
// when you log in. Never in a plain file, a log or git.
//
// If the program is built without QtKeychain (the qtkeychain-qt6-dev package is not installed),
// the token lives in memory only: after a restart you have to log in again. Inconvenient,
// but safe: nothing is written to disk.
//
// Keyring access is asynchronous (it goes over D-Bus), so the result arrives as a signal
// instead of a return value.
class TokenStore : public QObject
{
    Q_OBJECT

public:
    explicit TokenStore(QObject *parent = nullptr);

    // Whether persistent storage is available (built with QtKeychain).
    static bool isPersistent();

    void load();                              // → loaded(token) or failed(error)
    void save(const QString &refreshToken);   // → saved()       or failed(error)
    void clear();                             // → cleared()     or failed(error)

signals:
    void loaded(const QString &refreshToken); // empty string = no token yet (never logged in)
    void saved();
    void cleared();
    void failed(const QString &error);

private:
    void migrateLegacyToken();   // keyring only: picks up the token of the old audio_player build
    QString m_memoryToken;   // fallback without QtKeychain
};
