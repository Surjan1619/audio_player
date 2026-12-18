#include "Settings.h"

#include <QtGlobal>

namespace {
// Keys in one place, so they are not mistyped in different functions.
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
    m_settings.sync();   // write to disk right away, not "some time later"
}

int Settings::redirectPort() const
{
    return m_settings.value(kRedirectPortKey, kDefaultRedirectPort).toInt();
}

QString Settings::redirectUri() const
{
    // Exactly 127.0.0.1, not localhost: Spotify no longer accepts localhost in the Redirect URI.
    return QStringLiteral("http://127.0.0.1:%1/callback").arg(redirectPort());
}
