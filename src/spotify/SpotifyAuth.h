#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

class QNetworkAccessManager;
class QOAuth2AuthorizationCodeFlow;
class QOAuthHttpServerReplyHandler;
class Settings;
class TokenStore;

// Spotify login via OAuth 2.0 Authorization Code + PKCE (the flow is in docs/ARCHITECTURE.md).
//
// What the class does:
//   login()   opens the browser with the Spotify "Allow access?" page,
//               catches the answer at http://127.0.0.1:8888/callback and gets the tokens;
//   at startup restoreSession(): if the keyring has a refresh token, quietly gets a new
//               access token without the browser;
//   refreshes the access token itself before it expires (it lives 1 hour);
//   logout()  forgets the tokens and removes them from the keyring.
//
// QML sees this class as the SpotifyAuth type (the QML_ELEMENT macro) and can read its properties
// (Q_PROPERTY) and call Q_INVOKABLE methods.
class SpotifyAuth : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")

    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString userName READ userName NOTIFY userNameChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)

public:
    enum class State {
        LoggedOut,   // not logged in
        LoggingIn,   // waiting for the browser or refreshing the token
        LoggedIn,    // a working access token is available
    };
    Q_ENUM(State)   // so QML understands the values: SpotifyAuth.LoggedIn and so on

    SpotifyAuth(Settings &settings, TokenStore &tokenStore, QObject *parent = nullptr);
    ~SpotifyAuth() override;

    State state() const { return m_state; }
    QString userName() const { return m_userName; }
    QString errorString() const { return m_errorString; }

    // The current access token, for Web API requests (SpotifyApi).
    QString accessToken() const;

    // Get a new access token from the refresh token right now.
    // SpotifyApi calls this when the server answered 401 (the token expired earlier than we thought).
    // The result is the accessTokenChanged() signal.
    void refreshAccessToken();

    void restoreSession();
    Q_INVOKABLE void login();
    Q_INVOKABLE void logout();

signals:
    void stateChanged();
    void userNameChanged();
    void errorStringChanged();
    void accessTokenChanged();   // a new access token arrived (login, refresh)

private:
    void setState(State state);
    void setUserName(const QString &name);
    void setError(const QString &message);
    void onTokenChanged(const QString &token);
    void onRequestFailed();
    void fetchProfile();   // GET /v1/me: get the user name (and check that the token works)

    Settings &m_settings;
    TokenStore &m_tokenStore;
    QNetworkAccessManager *m_network = nullptr;
    QOAuth2AuthorizationCodeFlow *m_flow = nullptr;
    QOAuthHttpServerReplyHandler *m_replyHandler = nullptr;

    State m_state = State::LoggedOut;
    QString m_userName;
    QString m_errorString;
};
