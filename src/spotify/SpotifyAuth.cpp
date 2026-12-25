#include "SpotifyAuth.h"

#include "core/Settings.h"
#include "core/TokenStore.h"

#include <QDesktopServices>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QOAuth2AuthorizationCodeFlow>
#include <QOAuthHttpServerReplyHandler>

using namespace std::chrono_literals;

namespace {
const QUrl kAuthorizeUrl(QStringLiteral("https://accounts.spotify.com/authorize"));
const QUrl kTokenUrl(QStringLiteral("https://accounts.spotify.com/api/token"));
constexpr auto kRetryDelay = 30s;   // after a failed refresh at startup

// Which permissions we request: the user sees them as a list on the "Allow" page.
const QSet<QByteArray> kScopes = {
    "user-read-playback-state",     // what is playing and on which device
    "user-modify-playback-state",   // play/pause/next, volume, device (Premium required)
    "user-read-currently-playing",  // the queue
    "user-library-read",            // is the track in "Liked Songs"
    "user-library-modify",          // the heart
};
}

SpotifyAuth::SpotifyAuth(Settings &settings, TokenStore &tokenStore, QNetworkAccessManager &network,
                         QObject *parent)
    : QObject(parent)
    , m_settings(settings)
    , m_tokenStore(tokenStore)
    , m_flow(new QOAuth2AuthorizationCodeFlow(&network, this))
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
        QStringLiteral("<h2>Done! Go back to Surplay; you can close this window.</h2>"));
    m_flow->setReplyHandler(m_replyHandler);
    // The handler starts listening on a random port as soon as it is created. Stop that:
    // login() opens the right port, and only for as long as the browser needs it.
    m_replyHandler->close();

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
    // Qt reports "no network" and "the token was revoked" the same way (requestFailed), so look at
    // the answer itself. This signal comes first, before Qt reads the answer.
    connect(&network, &QNetworkAccessManager::finished, this, [this](QNetworkReply *reply) {
        if (reply->request().url().path() == kTokenUrl.path())
            m_tokenRejected = reply->peek(4096).contains("invalid_grant");
    });
    connect(m_flow, &QAbstractOAuth::requestFailed, this, &SpotifyAuth::onRequestFailed);

    // The browser is no longer needed once we have the code: close port 8888.
    connect(m_flow, &QAbstractOAuth::granted, m_replyHandler, &QOAuthHttpServerReplyHandler::close);

    connect(&m_tokenStore, &TokenStore::failed, this, [this](const QString &error) {
        setError(QStringLiteral("Keyring: %1").arg(error));
        if (m_restoring && m_flow->refreshToken().isEmpty()) {   // could not read the token
            m_restoring = false;
            setState(State::LoggedOut);
        }
    });

    m_retryTimer.setSingleShot(true);
    m_retryTimer.setInterval(kRetryDelay);
    connect(&m_retryTimer, &QTimer::timeout, this, &SpotifyAuth::refreshAccessToken);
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

    m_restoring = true;
    setState(State::LoggingIn);
    // Reading from the keyring is asynchronous: connect to loaded once (SingleShotConnection),
    // so later load() calls from other places do not end up here.
    connect(&m_tokenStore, &TokenStore::loaded, this, [this](const QString &refreshToken) {
        if (refreshToken.isEmpty()) {     // never logged in: wait for "Log in"
            m_restoring = false;
            setState(State::LoggedOut);
            return;
        }
        m_flow->setRefreshToken(refreshToken);
        m_flow->refreshTokens();          // POST /api/token grant_type=refresh_token
    }, Qt::SingleShotConnection);
    m_tokenStore.load();
}

void SpotifyAuth::login()
{
    if (!m_settings.hasClientId()) {
        setError(QStringLiteral("Client ID is not set: surplay --client-id <id>"));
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

    m_retryTimer.stop();
    m_restoring = false;
    m_tokenRejected = false;
    setError({});
    setState(State::LoggingIn);
    m_flow->grant();   // steps 1–3: generate code_verifier/challenge and open the browser
}

void SpotifyAuth::logout()
{
    m_replyHandler->close();
    m_retryTimer.stop();
    m_restoring = false;
    m_flow->setRefreshToken({});
    m_flow->setToken({});
    m_tokenStore.clear();
    setError({});
    setState(State::LoggedOut);
}

void SpotifyAuth::onTokenChanged(const QString &token)
{
    if (token.isEmpty())
        return;
    m_restoring = false;
    m_retryTimer.stop();
    emit accessTokenChanged();
    setError({});
    setState(State::LoggedIn);
}

void SpotifyAuth::onRequestFailed()
{
    m_replyHandler->close();

    // The access was revoked in the Spotify settings: the saved token is useless, forget it.
    if (m_tokenRejected) {
        m_tokenRejected = false;
        logout();
        setError(QStringLiteral("Spotify access has expired, please log in again"));
        return;
    }
    // Anything else (usually no network yet, right after the computer has started) says nothing
    // about the token: keep it and try again later.
    if (m_restoring) {
        setError(QStringLiteral("Cannot reach Spotify, trying again soon"));
        m_retryTimer.start();
        return;
    }
    if (m_state == State::LoggedIn)
        return;   // an auto-refresh failed: SpotifyApi asks for a new token when it needs one
    if (m_errorString.isEmpty())
        setError(QStringLiteral("Could not log in, please try again"));
    setState(State::LoggedOut);
}

void SpotifyAuth::setState(State state)
{
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged();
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
