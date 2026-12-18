#include "TokenStore.h"

#include <QTimer>

#ifdef HAVE_QTKEYCHAIN
#include <qt6keychain/keychain.h>
#endif

namespace {
// How the entry is named in the keyring (visible in "Passwords and Keys" → seahorse).
constexpr auto kService = "surplay";
constexpr auto kKey = "spotify_refresh_token";
// The program used to be called audio_player and kept its token under that name.
// load() picks it up from there once and moves it to kService (see migrateLegacyToken()).
constexpr auto kLegacyService = "audio_player";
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
            migrateLegacyToken();         // nothing under the new name: maybe under the old one
        else
            emit failed(job->errorString());
    });
    job->start();
}

// Reads the token saved by the old audio_player build. If it is there: emit loaded() as if it
// had been under the new name, write it under kService and delete the old entry.
// The write and delete jobs emit nothing: for the rest of the program this is a normal load().
void TokenStore::migrateLegacyToken()
{
    auto *read = new QKeychain::ReadPasswordJob(kLegacyService, this);
    read->setAutoDelete(true);
    read->setKey(kKey);
    connect(read, &QKeychain::Job::finished, this, [this, read] {
        if (read->error() != QKeychain::NoError) {
            emit loaded({});              // never logged in yet: not an error
            return;
        }
        const QString token = read->textData();
        emit loaded(token);

        auto *write = new QKeychain::WritePasswordJob(kService, this);
        write->setAutoDelete(true);
        write->setKey(kKey);
        write->setTextData(token);
        connect(write, &QKeychain::Job::finished, this, [this, write] {
            if (write->error() != QKeychain::NoError)
                return;                   // keep the old entry: next start tries again
            auto *remove = new QKeychain::DeletePasswordJob(kLegacyService, this);
            remove->setAutoDelete(true);
            remove->setKey(kKey);
            remove->start();
        });
        write->start();
    });
    read->start();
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
    // Also forget a token left under the old name, so that "Log out" really logs out
    // (otherwise the next load() would migrate it back). No signals: errors here do not matter.
    auto *legacy = new QKeychain::DeletePasswordJob(kLegacyService, this);
    legacy->setAutoDelete(true);
    legacy->setKey(kKey);
    legacy->start();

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
