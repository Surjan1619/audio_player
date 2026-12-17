#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

class QNetworkAccessManager;
class QOAuth2AuthorizationCodeFlow;
class QOAuthHttpServerReplyHandler;
class Settings;
class TokenStore;

// Вход в Spotify по OAuth 2.0 Authorization Code + PKCE (схема — в docs/ARCHITECTURE.md).
//
// Что делает класс:
//   login()   — открывает браузер со страницей Spotify «Разрешить доступ?»,
//               ловит ответ на http://127.0.0.1:8888/callback и получает токены;
//   при старте — restoreSession(): если в keyring есть refresh-токен, тихо получает новый
//               access-токен без браузера;
//   сам обновляет access-токен до истечения (он живёт 1 час);
//   logout()  — забывает токены и удаляет их из keyring.
//
// QML видит этот класс как тип SpotifyAuth (макрос QML_ELEMENT) и может читать его свойства
// (Q_PROPERTY) и вызывать методы с Q_INVOKABLE.
class SpotifyAuth : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Создаётся в main.cpp")

    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString userName READ userName NOTIFY userNameChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)

public:
    enum class State {
        LoggedOut,   // не вошли
        LoggingIn,   // ждём браузер или обновляем токен
        LoggedIn,    // есть рабочий access-токен
    };
    Q_ENUM(State)   // чтобы QML понимал значения: SpotifyAuth.LoggedIn и т.п.

    SpotifyAuth(Settings &settings, TokenStore &tokenStore, QObject *parent = nullptr);
    ~SpotifyAuth() override;

    State state() const { return m_state; }
    QString userName() const { return m_userName; }
    QString errorString() const { return m_errorString; }

    // Текущий access-токен — для запросов к Web API (SpotifyApi).
    QString accessToken() const;

    // Получить новый access-токен по refresh-токену прямо сейчас.
    // SpotifyApi вызывает это, если сервер ответил 401 (токен истёк раньше, чем мы думали).
    // Результат — сигнал accessTokenChanged().
    void refreshAccessToken();

    void restoreSession();
    Q_INVOKABLE void login();
    Q_INVOKABLE void logout();

signals:
    void stateChanged();
    void userNameChanged();
    void errorStringChanged();
    void accessTokenChanged();   // пришёл новый access-токен (вход, обновление)

private:
    void setState(State state);
    void setUserName(const QString &name);
    void setError(const QString &message);
    void onTokenChanged(const QString &token);
    void onRequestFailed();
    void fetchProfile();   // GET /v1/me — узнать имя пользователя (заодно проверка, что токен рабочий)

    Settings &m_settings;
    TokenStore &m_tokenStore;
    QNetworkAccessManager *m_network = nullptr;
    QOAuth2AuthorizationCodeFlow *m_flow = nullptr;
    QOAuthHttpServerReplyHandler *m_replyHandler = nullptr;

    State m_state = State::LoggedOut;
    QString m_userName;
    QString m_errorString;
};
