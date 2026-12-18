#include "SpotifyAuth.h"

#include "core/Settings.h"
#include "core/TokenStore.h"

#include <QDesktopServices>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QOAuth2AuthorizationCodeFlow>
#include <QOAuthHttpServerReplyHandler>

using namespace std::chrono_literals;

namespace {
const QUrl kAuthorizeUrl(QStringLiteral("https://accounts.spotify.com/authorize"));
const QUrl kTokenUrl(QStringLiteral("https://accounts.spotify.com/api/token"));
const QUrl kMeUrl(QStringLiteral("https://api.spotify.com/v1/me"));

// Which permissions we request. The user sees them as a list on the "Allow" page.
// Request everything needed for stages 4–9 at once, so there is no need to log in again later.
const QSet<QByteArray> kScopes = {
    "user-read-private",            // name, country, subscription type
    "user-read-playback-state",     // what is playing and on which device
    "user-modify-playback-state",   // play/pause/next, queue (Premium required)
    "user-read-currently-playing",
    "playlist-read-private",
    "playlist-modify-private",
    "playlist-modify-public",
    "user-library-read",
};
}

SpotifyAuth::SpotifyAuth(Settings &settings, TokenStore &tokenStore, QObject *parent)
    : QObject(parent)
    , m_settings(settings)
    , m_tokenStore(tokenStore)
    , m_network(new QNetworkAccessManager(this))
    , m_flow(new QOAuth2AuthorizationCodeFlow(m_network, this))
    , m_replyHandler(new QOAuthHttpServerReplyHandler(this))
{
    // --- OAuth setup ---
    m_flow->setClientIdentifier(m_settings.clientId());   // NO client secret: we use PKCE
    m_flow->setAuthorizationUrl(kAuthorizeUrl);
    m_flow->setTokenUrl(kTokenUrl);
    m_flow->setRequestedScopeTokens(kScopes);
    m_flow->setPkceMethod(QOAuth2AuthorizationCodeFlow::PkceMethod::S256);  // the default anyway, written for clarity
    m_flow->setAutoRefresh(true);            // refresh the access token ourselves...
    m_flow->setRefreshLeadTime(60s);         // ...a minute before it expires

    // Local HTTP server that Spotify redirects the browser to after "Allow".
    // The address must match the Redirect URI in the Developer Dashboard character for character.
    m_replyHandler->setCallbackHost(QStringLiteral("127.0.0.1"));
    m_replyHandler->setCallbackPath(QStringLiteral("/callback"));
    m_replyHandler->setCallbackText(
        QStringLiteral("<h2>Done! Go back to Audio Player; you can close this window.</h2>"));
    m_flow->setReplyHandler(m_replyHandler);

    // --- Reacting to OAuth events ---

    // Step 3 of the flow: Qt has prepared the URL with all parameters (client_id, code_challenge, scope…),
    // all that is left is to open it in the browser.
    connect(m_flow, &QAbstractOAuth::authorizeWithBrowser, this, &QDesktopServices::openUrl);

    // A new access token arrived: after login, after the refresh at startup, after an auto-refresh.
    connect(m_flow, &QAbstractOAuth::tokenChanged, this, &SpotifyAuth::onTokenChanged);

    // Spotify sometimes issues a new refresh token instead of the old one, so save it every time.
    connect(m_flow, &QAbstractOAuth2::refreshTokenChanged, this, [this](const QString &token) {
        if (!token.isEmpty())
            m_tokenStore.save(token);
    });

    // Errors: the user clicked "Cancel", the network is down, the refresh token was revoked, etc.
    connect(m_flow, &QAbstractOAuth2::serverReportedErrorOccurred, this,
            [this](const QString &error, const QString &description) {
                setError(description.isEmpty() ? error : description);
            });
    connect(m_flow, &QAbstractOAuth::requestFailed, this, &SpotifyAuth::onRequestFailed);

    // The browser is no longer needed once we have the code: close port 8888.
    connect(m_flow, &QAbstractOAuth::granted, m_replyHandler, &QOAuthHttpServerReplyHandler::close);

    connect(&m_tokenStore, &TokenStore::failed, this, [this](const QString &error) {
        setError(QStringLiteral("Keyring: %1").arg(error));
    });
}

SpotifyAuth::~SpotifyAuth() = default;

QString SpotifyAuth::accessToken() const
{
    return m_flow->token();
}

void SpotifyAuth::refreshAccessToken()
{
    if (!m_flow->refreshToken().isEmpty())
        m_flow->refreshTokens();
}

void SpotifyAuth::restoreSession()
{
    if (!m_settings.hasClientId())
        return;

    // Reading from the keyring is asynchronous: connect to loaded once (SingleShotConnection),
    // so later load() calls from other places do not end up here.
    connect(&m_tokenStore, &TokenStore::loaded, this, [this](const QString &refreshToken) {
        if (refreshToken.isEmpty())
            return;                       // never logged in: wait for the "Log in" button
        setState(State::LoggingIn);
        m_flow->setRefreshToken(refreshToken);
        m_flow->refreshTokens();          // POST /api/token grant_type=refresh_token
    }, Qt::SingleShotConnection);
    m_tokenStore.load();
}

void SpotifyAuth::login()
{
    if (!m_settings.hasClientId()) {
        setError(QStringLiteral("Client ID is not set: ./build/audio_player --client-id <id>"));
        return;
    }
    if (!m_replyHandler->isListening()
        && !m_replyHandler->listen(QHostAddress::LocalHost, quint16(m_settings.redirectPort()))) {
        setError(QStringLiteral("Port %1 is busy, cannot receive the answer from Spotify")
                     .arg(m_settings.redirectPort()));
        return;
    }
    if (m_replyHandler->callback() != m_settings.redirectUri())
        qWarning() << "Redirect URI does not match:" << m_replyHandler->callback()
                   << "vs" << m_settings.redirectUri();

    setError({});
    setState(State::LoggingIn);
    m_flow->grant();   // steps 1–3: generate code_verifier/challenge and open the browser
}

void SpotifyAuth::logout()
{
    m_replyHandler->close();
    m_flow->setRefreshToken({});
    m_flow->setToken({});
    m_tokenStore.clear();
    setUserName({});
    setError({});
    setState(State::LoggedOut);
}

void SpotifyAuth::onTokenChanged(const QString &token)
{
    if (token.isEmpty())
        return;
    emit accessTokenChanged();
    // The name is requested once; the profile does not change on a token auto-refresh.
    if (m_userName.isEmpty())
        fetchProfile();
    else
        setState(State::LoggedIn);
}

void SpotifyAuth::onRequestFailed()
{
    // If the refresh at startup failed (the token was revoked in the Spotify settings),
    // the old refresh token is useless: delete it and ask to log in again.
    if (m_state == State::LoggingIn && m_userName.isEmpty())
        m_tokenStore.clear();
    if (m_errorString.isEmpty())
        setError(QStringLiteral("Could not log in. Please try again."));
    m_replyHandler->close();
    setState(m_userName.isEmpty() ? State::LoggedOut : State::LoggedIn);
}

void SpotifyAuth::fetchProfile()
{
    // The first real Web API request. At stage 4 this moves into the SpotifyApi class.
    QNetworkRequest request(kMeUrl);
    request.setRawHeader("Authorization", "Bearer " + m_flow->token().toUtf8());

    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();   // the reply is no longer needed: delete it once we are back in the event loop
        if (reply->error() != QNetworkReply::NoError) {
            setError(QStringLiteral("Could not get the profile: %1").arg(reply->errorString()));
            setState(State::LoggedOut);
            return;
        }
        const QJsonObject me = QJsonDocument::fromJson(reply->readAll()).object();
        const QString name = me.value("display_name").toString();
        setUserName(name.isEmpty() ? me.value("id").toString() : name);
        setError({});
        setState(State::LoggedIn);
    });
}

void SpotifyAuth::setState(State state)
{
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged();
}

void SpotifyAuth::setUserName(const QString &name)
{
    if (m_userName == name)
        return;
    m_userName = name;
    emit userNameChanged();
}

void SpotifyAuth::setError(const QString &message)
{
    if (m_errorString == message)
        return;
    if (!message.isEmpty())
        qWarning().noquote() << "SpotifyAuth:" << message;
    m_errorString = message;
    emit errorStringChanged();
}
