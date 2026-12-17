#pragma once

#include <QObject>
#include <QString>

// Хранилище refresh-токена Spotify.
//
// Refresh-токен — это фактически пароль к твоему аккаунту Spotify (с ним можно получать
// новые access-токены сколько угодно). Поэтому он хранится в системном keyring
// (в GNOME — «Пароли и ключи» / gnome-keyring), который шифрует данные и открывается
// вместе с входом в систему. Никогда — в обычном файле, логе или git.
//
// Если программа собрана без QtKeychain (пакет qtkeychain-qt6-dev не установлен),
// токен живёт только в памяти: после перезапуска придётся войти заново. Это неудобно,
// но безопасно — на диск ничего не пишется.
//
// Работа с keyring асинхронная (идёт через D-Bus), поэтому результат приходит сигналом,
// а не возвращается из функции.
class TokenStore : public QObject
{
    Q_OBJECT

public:
    explicit TokenStore(QObject *parent = nullptr);

    // Есть ли постоянное хранилище (собрано ли с QtKeychain).
    static bool isPersistent();

    void load();                              // → loaded(token) или failed(error)
    void save(const QString &refreshToken);   // → saved()       или failed(error)
    void clear();                             // → cleared()     или failed(error)

signals:
    void loaded(const QString &refreshToken); // пустая строка = токена ещё нет (не входили)
    void saved();
    void cleared();
    void failed(const QString &error);

private:
    QString m_memoryToken;   // запасной вариант без QtKeychain
};
