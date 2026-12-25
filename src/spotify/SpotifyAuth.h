#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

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
class SpotifyAuth : public QObject
{
    Q_OBJECT

public:
    enum class State {
        LoggedOut,   // not logged in
        LoggingIn,   // waiting for the browser or refreshing the token
        LoggedIn,    // a working access token is available
    };

    SpotifyAuth(Settings &settings, TokenStore &tokenStore, QNetworkAccessManager &network,
                QObject *parent = nullptr);
    ~SpotifyAuth() override;

    State state() const { return m_state; }
    // Logging in quietly with the saved token: nothing for the user to do.
    bool isRestoring() const { return m_restoring; }
    QString errorString() const { return m_errorString; }

    // The current access token, for Web API requests (SpotifyApi).
    QString accessToken() const;

    // Get a new access token from the refresh token right now.
    // SpotifyApi calls this when the server answered 401 (the token expired earlier than we thought).
    // The result is the accessTokenChanged() signal.
    void refreshAccessToken();

    void restoreSession();
    void login();
    void logout();

signals:
    void stateChanged();
    void errorStringChanged();
    void accessTokenChanged();   // a new access token arrived (login, refresh)

private:
    void setState(State state);
    void setError(const QString &message);
    void onTokenChanged(const QString &token);
    void onRequestFailed();

    Settings &m_settings;
    TokenStore &m_tokenStore;
    QOAuth2AuthorizationCodeFlow *m_flow = nullptr;
    QOAuthHttpServerReplyHandler *m_replyHandler = nullptr;

    State m_state = State::LoggedOut;
    QString m_errorString;
    bool m_restoring = false;
    bool m_tokenRejected = false;   // Spotify said the refresh token is no longer valid
    QTimer m_retryTimer;            // no network at startup: try again a bit later
};
