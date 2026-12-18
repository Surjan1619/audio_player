#include "LibrespotProcess.h"

#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>

namespace {
constexpr int kMaxFailures = 5;          // after this many crashes in a row we stop restarting
constexpr qint64 kStableUptimeMs = 30000; // ran longer than this: the crash was "random", reset the counter
constexpr int kMaxAudioKeyErrors = 3;    // this many key refusals in a row is no accident
constexpr auto kEnabledKey = "librespot/enabled";
}

bool LibrespotProcess::isEnabledInSettings()
{
    return QSettings().value(kEnabledKey, true).toBool();
}

void LibrespotProcess::setEnabledInSettings(bool enabled)
{
    QSettings settings;
    settings.setValue(kEnabledKey, enabled);
    settings.sync();
}

LibrespotProcess::LibrespotProcess(QObject *parent)
    : QObject(parent)
    , m_executable(findExecutable())
{
    if (m_executable.isEmpty())
        m_state = State::NotInstalled;
    else if (!isEnabledInSettings())
        setState(State::Disabled, QStringLiteral("Disabled: Spotify does not give this account keys "
                                                 "for librespot. Re-enable: --enable-librespot"));

    // stdout and stderr into one stream: librespot logs to stderr, but "Browse to:" goes to stdout.
    m_process.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_process, &QProcess::readyRead, this, &LibrespotProcess::onOutput);
    connect(&m_process, &QProcess::finished, this, &LibrespotProcess::onFinished);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            setState(State::Failed, QStringLiteral("Could not start %1").arg(m_executable));
    });

    m_restartTimer.setSingleShot(true);
    connect(&m_restartTimer, &QTimer::timeout, this, &LibrespotProcess::launch);
}

LibrespotProcess::~LibrespotProcess()
{
    stop();
}

QString LibrespotProcess::findExecutable()
{
    // First a normal PATH lookup, then ~/.cargo/bin, which GUI programs often lack in PATH.
    QString path = QStandardPaths::findExecutable(QStringLiteral("librespot"));
    if (path.isEmpty()) {
        path = QStandardPaths::findExecutable(QStringLiteral("librespot"),
                                              { QDir::homePath() + QStringLiteral("/.cargo/bin") });
    }
    return path;
}

QString LibrespotProcess::deviceName() const
{
    // The name under which librespot appears in the Spotify device list.
    return QStringLiteral("Audio Player (%1)").arg(QSysInfo::machineHostName());
}

QString LibrespotProcess::cacheDir() const
{
    // ~/.cache/audio_player/audio_player/librespot: librespot keeps its credentials and volume here.
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
           + QStringLiteral("/librespot");
}

QString LibrespotProcess::credentialsFile() const
{
    return cacheDir() + QStringLiteral("/credentials.json");
}

void LibrespotProcess::start()
{
    if (m_state == State::NotInstalled || m_state == State::Disabled
        || m_process.state() != QProcess::NotRunning || m_restartTimer.isActive())
        return;
    m_failures = 0;
    m_stopping = false;
    launch();
}

void LibrespotProcess::launch()
{
    QDir().mkpath(cacheDir());

    const bool firstLogin = !QFile::exists(credentialsFile());
    const QStringList args = {
        QStringLiteral("--name"), deviceName(),
        QStringLiteral("--device-type"), QStringLiteral("computer"),
        QStringLiteral("--backend"), QStringLiteral("pulseaudio"),   // on Ubuntu this is PipeWire
        QStringLiteral("--bitrate"), QStringLiteral("320"),
        QStringLiteral("--cache"), cacheDir(),
        // A saved login exists: librespot uses it; otherwise it opens the browser to log in.
        QStringLiteral("--enable-oauth"),
        // Do not store audio on disk: caching content is against Spotify's rules,
        // and we do not need it.
        QStringLiteral("--disable-audio-cache"),
        // Do not announce the device on the local network (zeroconf): only we control it.
        QStringLiteral("--disable-discovery"),
        QStringLiteral("--initial-volume"), QStringLiteral("70"),
    };

    m_outputBuffer.clear();
    m_badCredentials = false;
    m_audioKeyErrors = 0;
    setState(State::Starting,
             firstLogin ? QStringLiteral("First run: confirm the librespot login in the browser")
                        : QString());
    qInfo().noquote() << "librespot: starting" << (firstLogin ? "(browser login)"
                                                            : "(saved login)");
    m_uptime.start();
    m_process.start(m_executable, args);
}

void LibrespotProcess::stop()
{
    m_restartTimer.stop();
    if (m_process.state() == QProcess::NotRunning) {
        if (m_state != State::NotInstalled && m_state != State::Disabled)
            setState(State::Stopped);
        return;
    }
    m_stopping = true;
    m_process.terminate();                 // politely: SIGTERM
    if (!m_process.waitForFinished(2000))
        m_process.kill();                  // did not obey within 2 s: force it
    setState(State::Stopped);
}

void LibrespotProcess::onOutput()
{
    m_outputBuffer += m_process.readAll();

    // Parse the output line by line; keep an incomplete last line until the next chunk.
    qsizetype newline;
    while ((newline = m_outputBuffer.indexOf('\n')) >= 0) {
        const QString line = QString::fromUtf8(m_outputBuffer.left(newline)).trimmed();
        m_outputBuffer.remove(0, newline + 1);
        if (line.isEmpty())
            continue;

        // The verbose librespot log only with AUDIO_PLAYER_DEBUG=1,
        // errors and warnings always.
        if (qEnvironmentVariableIsSet("AUDIO_PLAYER_DEBUG")
            || line.contains(QLatin1String(" ERROR ")) || line.contains(QLatin1String(" WARN "))) {
            qInfo().noquote() << "librespot:" << line;
        }

        if (line.contains(QLatin1String("error audio key"))) {
            // Spotify refused a decryption key. Once can happen (network glitch),
            // several in a row means this account is not given keys for librespot.
            if (++m_audioKeyErrors >= kMaxAudioKeyErrors) {
                setEnabledInSettings(false);
                stop();
                setState(State::Disabled,
                         QStringLiteral("Spotify does not give this account decryption keys for "
                                        "librespot (known issue, librespot #1649). Built-in audio "
                                        "is disabled: play through your phone or the official client. "
                                        "Try again: --enable-librespot"));
                qWarning().noquote() << "librespot disabled:" << m_errorString;
                return;   // the process is stopped: nothing more to parse
            }
        } else if (line.contains(QLatin1String("Unable to load key"))) {
            // The same event, second log line: do not count it twice.
        } else if (line.contains(QLatin1String("INVALID_CREDENTIALS"))
            || line.contains(QLatin1String("Bad credentials"))) {
            m_badCredentials = true;
        } else if (line.contains(QLatin1String("Authenticated as"))) {
            // Login succeeded. The failure counter is NOT reset here: after login librespot
            // still connects to Spotify Connect, and that can fail too.
            setState(State::Running);
        } else if (line.startsWith(QLatin1String("Browse to:"))) {
            qInfo().noquote() << "librespot: confirm the login in the browser (once)";
        }
    }
}

void LibrespotProcess::onFinished(int exitCode, QProcess::ExitStatus status)
{
    if (m_stopping) {
        m_stopping = false;
        return;
    }

    // Ran for a long time and then crashed: that is not "crashes right away", start counting again.
    if (m_uptime.elapsed() > kStableUptimeMs)
        m_failures = 0;
    ++m_failures;
    qWarning() << "librespot exited: code" << exitCode
               << (status == QProcess::CrashExit ? "(crashed)" : "")
               << "- attempt" << m_failures << "of" << kMaxFailures;

    // Spotify rejected the saved login: delete it, the next run will open the browser.
    if (m_badCredentials) {
        QFile::remove(credentialsFile());
        qInfo() << "librespot: saved login rejected, the next run will ask to log in in the browser";
    }

    if (m_failures >= kMaxFailures) {
        setState(State::Failed, QStringLiteral("librespot does not start. Run the program with "
                                               "AUDIO_PLAYER_DEBUG=1 to see its log."));
        return;
    }

    // The delay grows: 2 s, 4 s, 8 s, 16 s, so we do not hammer Spotify with restarts.
    const int delayMs = 2000 * (1 << (m_failures - 1));
    setState(State::Starting, QStringLiteral("Restarting librespot in %1 s").arg(delayMs / 1000));
    m_restartTimer.start(delayMs);
}

void LibrespotProcess::setState(State state, const QString &message)
{
    if (m_state == state && m_errorString == message)
        return;
    m_state = state;
    m_errorString = message;
    if (!message.isEmpty() && state == State::Failed)
        qWarning().noquote() << "librespot:" << message;
    emit stateChanged();
}
