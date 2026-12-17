#include "Settings.h"

#include <QtGlobal>

namespace {
// Ключи в одном месте, чтобы не опечататься в разных функциях.
constexpr auto kClientIdKey = "spotify/client_id";
constexpr auto kRedirectPortKey = "spotify/redirect_port";
constexpr int kDefaultRedirectPort = 8888;
}

QString Settings::clientId() const
{
    const QString fromEnv = qEnvironmentVariable("SPOTIFY_CLIENT_ID").trimmed();
    if (!fromEnv.isEmpty())
        return fromEnv;
    return m_settings.value(kClientIdKey).toString().trimmed();
}

void Settings::setClientId(const QString &id)
{
    m_settings.setValue(kClientIdKey, id.trimmed());
    m_settings.sync();   // записать на диск сразу, а не «когда-нибудь»
}

int Settings::redirectPort() const
{
    return m_settings.value(kRedirectPortKey, kDefaultRedirectPort).toInt();
}

QString Settings::redirectUri() const
{
    // Именно 127.0.0.1, а не localhost: Spotify больше не принимает localhost в Redirect URI.
    return QStringLiteral("http://127.0.0.1:%1/callback").arg(redirectPort());
}
