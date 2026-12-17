#include "TokenStore.h"

#include <QTimer>

#ifdef HAVE_QTKEYCHAIN
#include <qt6keychain/keychain.h>
#endif

namespace {
// Как запись будет называться в keyring (видно в программе «Пароли и ключи» → seahorse).
constexpr auto kService = "audio_player";
constexpr auto kKey = "spotify_refresh_token";
}

TokenStore::TokenStore(QObject *parent)
    : QObject(parent)
{
}

bool TokenStore::isPersistent()
{
#ifdef HAVE_QTKEYCHAIN
    return true;
#else
    return false;
#endif
}

#ifdef HAVE_QTKEYCHAIN

// Схема у всех трёх функций одинаковая:
//   1. создаём «задание» (Job) для keyring;
//   2. подписываемся на его сигнал finished;
//   3. запускаем start() и сразу выходим — ответ придёт позже, в лямбду.
// setAutoDelete(true): задание само удалится после finished, утечки памяти не будет.

void TokenStore::load()
{
    auto *job = new QKeychain::ReadPasswordJob(kService, this);
    job->setAutoDelete(true);
    job->setKey(kKey);
    connect(job, &QKeychain::Job::finished, this, [this, job] {
        if (job->error() == QKeychain::NoError)
            emit loaded(job->textData());
        else if (job->error() == QKeychain::EntryNotFound)
            emit loaded({});              // ещё не входили — это не ошибка
        else
            emit failed(job->errorString());
    });
    job->start();
}

void TokenStore::save(const QString &refreshToken)
{
    auto *job = new QKeychain::WritePasswordJob(kService, this);
    job->setAutoDelete(true);
    job->setKey(kKey);
    job->setTextData(refreshToken);
    connect(job, &QKeychain::Job::finished, this, [this, job] {
        if (job->error() == QKeychain::NoError)
            emit saved();
        else
            emit failed(job->errorString());
    });
    job->start();
}

void TokenStore::clear()
{
    auto *job = new QKeychain::DeletePasswordJob(kService, this);
    job->setAutoDelete(true);
    job->setKey(kKey);
    connect(job, &QKeychain::Job::finished, this, [this, job] {
        if (job->error() == QKeychain::NoError || job->error() == QKeychain::EntryNotFound)
            emit cleared();
        else
            emit failed(job->errorString());
    });
    job->start();
}

#else  // без QtKeychain: только память

// Сигналы испускаем через QTimer::singleShot(0, ...), то есть «на следующем шаге цикла событий».
// Так поведение такое же асинхронное, как с keyring, и вызывающий код не надо переписывать.

void TokenStore::load()
{
    QTimer::singleShot(0, this, [this] { emit loaded(m_memoryToken); });
}

void TokenStore::save(const QString &refreshToken)
{
    m_memoryToken = refreshToken;
    QTimer::singleShot(0, this, [this] { emit saved(); });
}

void TokenStore::clear()
{
    m_memoryToken.clear();
    QTimer::singleShot(0, this, [this] { emit cleared(); });
}

#endif
