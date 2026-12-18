#include "TokenStore.h"

#include <QTimer>

#ifdef HAVE_QTKEYCHAIN
#include <qt6keychain/keychain.h>
#endif

namespace {
// How the entry is named in the keyring (visible in "Passwords and Keys" → seahorse).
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

// All three functions follow the same pattern:
//   1. create a keyring "job";
//   2. subscribe to its finished signal;
//   3. call start() and return immediately: the answer arrives later, in the lambda.
// setAutoDelete(true): the job deletes itself after finished, so there is no memory leak.

void TokenStore::load()
{
    auto *job = new QKeychain::ReadPasswordJob(kService, this);
    job->setAutoDelete(true);
    job->setKey(kKey);
    connect(job, &QKeychain::Job::finished, this, [this, job] {
        if (job->error() == QKeychain::NoError)
            emit loaded(job->textData());
        else if (job->error() == QKeychain::EntryNotFound)
            emit loaded({});              // never logged in yet: not an error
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

#else  // without QtKeychain: memory only

// Signals are emitted via QTimer::singleShot(0, ...), i.e. "on the next event-loop iteration".
// That keeps the behaviour as asynchronous as with the keyring, so calling code does not change.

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
