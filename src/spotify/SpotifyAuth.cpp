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

// Какие права просим. Пользователь увидит их списком на странице «Разрешить».
// Просим сразу всё, что понадобится на этапах 4–9, чтобы потом не входить заново.
const QSet<QByteArray> kScopes = {
    "user-read-private",            // имя, страна, тип подписки
    "user-read-playback-state",     // что играет и на каком устройстве
    "user-modify-playback-state",   // play/pause/next, очередь (нужен Premium)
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
    // --- Настройка OAuth ---
    m_flow->setClientIdentifier(m_settings.clientId());   // client secret НЕ задаём: у нас PKCE
    m_flow->setAuthorizationUrl(kAuthorizeUrl);
    m_flow->setTokenUrl(kTokenUrl);
    m_flow->setRequestedScopeTokens(kScopes);
    m_flow->setPkceMethod(QOAuth2AuthorizationCodeFlow::PkceMethod::S256);  // и так по умолчанию, пишем для ясности
    m_flow->setAutoRefresh(true);            // обновлять access-токен самим...
    m_flow->setRefreshLeadTime(60s);         // ...за минуту до истечения

    // Локальный HTTP-сервер, на который Spotify вернёт браузер после «Разрешить».
    // Адрес должен совпасть с Redirect URI в Developer Dashboard символ в символ.
    m_replyHandler->setCallbackHost(QStringLiteral("127.0.0.1"));
    m_replyHandler->setCallbackPath(QStringLiteral("/callback"));
    m_replyHandler->setCallbackText(
        QStringLiteral("<h2>Готово! Вернитесь в Audio Player — это окно можно закрыть.</h2>"));
    m_flow->setReplyHandler(m_replyHandler);

    // --- Реакция на события OAuth ---

    // Шаг 3 схемы: Qt подготовил ссылку со всеми параметрами (client_id, code_challenge, scope…),
    // нам осталось открыть её в браузере.
    connect(m_flow, &QAbstractOAuth::authorizeWithBrowser, this, &QDesktopServices::openUrl);

    // Пришёл новый access-токен: после входа, после обновления при старте, после автообновления.
    connect(m_flow, &QAbstractOAuth::tokenChanged, this, &SpotifyAuth::onTokenChanged);

    // Spotify иногда выдаёт новый refresh-токен вместо старого — сохраняем каждый раз.
    connect(m_flow, &QAbstractOAuth2::refreshTokenChanged, this, [this](const QString &token) {
        if (!token.isEmpty())
            m_tokenStore.save(token);
    });

    // Ошибки: пользователь нажал «Отмена», сеть недоступна, refresh-токен отозван и т.п.
    connect(m_flow, &QAbstractOAuth2::serverReportedErrorOccurred, this,
            [this](const QString &error, const QString &description) {
                setError(description.isEmpty() ? error : description);
            });
    connect(m_flow, &QAbstractOAuth::requestFailed, this, &SpotifyAuth::onRequestFailed);

    // Сам браузер больше не нужен после получения кода — закрываем порт 8888.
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

    // Чтение из keyring асинхронное: подключаемся к loaded один раз (SingleShotConnection),
    // чтобы последующие load() из других мест сюда не попадали.
    connect(&m_tokenStore, &TokenStore::loaded, this, [this](const QString &refreshToken) {
        if (refreshToken.isEmpty())
            return;                       // ещё не входили — ждём кнопку «Войти»
        setState(State::LoggingIn);
        m_flow->setRefreshToken(refreshToken);
        m_flow->refreshTokens();          // POST /api/token grant_type=refresh_token
    }, Qt::SingleShotConnection);
    m_tokenStore.load();
}

void SpotifyAuth::login()
{
    if (!m_settings.hasClientId()) {
        setError(QStringLiteral("Client ID не задан: ./build/audio_player --client-id <id>"));
        return;
    }
    if (!m_replyHandler->isListening()
        && !m_replyHandler->listen(QHostAddress::LocalHost, quint16(m_settings.redirectPort()))) {
        setError(QStringLiteral("Порт %1 занят — не могу принять ответ от Spotify")
                     .arg(m_settings.redirectPort()));
        return;
    }
    if (m_replyHandler->callback() != m_settings.redirectUri())
        qWarning() << "Redirect URI не совпадает:" << m_replyHandler->callback()
                   << "vs" << m_settings.redirectUri();

    setError({});
    setState(State::LoggingIn);
    m_flow->grant();   // шаги 1–3: сгенерировать code_verifier/challenge и открыть браузер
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
    // Имя запрашиваем один раз; при автообновлении токена профиль не меняется.
    if (m_userName.isEmpty())
        fetchProfile();
    else
        setState(State::LoggedIn);
}

void SpotifyAuth::onRequestFailed()
{
    // Если обновление при старте не удалось (токен отозвали в настройках Spotify),
    // старый refresh-токен бесполезен — удаляем его и просим войти заново.
    if (m_state == State::LoggingIn && m_userName.isEmpty())
        m_tokenStore.clear();
    if (m_errorString.isEmpty())
        setError(QStringLiteral("Не удалось войти. Попробуйте ещё раз."));
    m_replyHandler->close();
    setState(m_userName.isEmpty() ? State::LoggedOut : State::LoggedIn);
}

void SpotifyAuth::fetchProfile()
{
    // Первый настоящий запрос к Web API. На этапе 4 это переедет в класс SpotifyApi.
    QNetworkRequest request(kMeUrl);
    request.setRawHeader("Authorization", "Bearer " + m_flow->token().toUtf8());

    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();   // ответ больше не нужен — удалить, когда вернёмся в цикл событий
        if (reply->error() != QNetworkReply::NoError) {
            setError(QStringLiteral("Не удалось получить профиль: %1").arg(reply->errorString()));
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
