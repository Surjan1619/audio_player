#include "LibrespotProcess.h"

#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>

namespace {
constexpr int kMaxFailures = 5;          // после стольких падений подряд перестаём перезапускать
constexpr qint64 kStableUptimeMs = 30000; // проработал дольше — значит, падение «случайное», счётчик с нуля
constexpr int kMaxAudioKeyErrors = 3;    // столько отказов в ключе подряд — это не случайность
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
        setState(State::Disabled, QStringLiteral("Выключен: Spotify не выдаёт этому аккаунту ключи "
                                                 "для librespot. Включить: --enable-librespot"));

    // stdout и stderr — в один поток: librespot пишет лог в stderr, а «Browse to:» — в stdout.
    m_process.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_process, &QProcess::readyRead, this, &LibrespotProcess::onOutput);
    connect(&m_process, &QProcess::finished, this, &LibrespotProcess::onFinished);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            setState(State::Failed, QStringLiteral("Не удалось запустить %1").arg(m_executable));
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
    // Сначала обычный поиск в PATH, потом ~/.cargo/bin — его часто нет в PATH у GUI-программ.
    QString path = QStandardPaths::findExecutable(QStringLiteral("librespot"));
    if (path.isEmpty()) {
        path = QStandardPaths::findExecutable(QStringLiteral("librespot"),
                                              { QDir::homePath() + QStringLiteral("/.cargo/bin") });
    }
    return path;
}

QString LibrespotProcess::deviceName() const
{
    // Имя, под которым librespot появится в списке устройств Spotify.
    return QStringLiteral("Audio Player (%1)").arg(QSysInfo::machineHostName());
}

QString LibrespotProcess::cacheDir() const
{
    // ~/.cache/audio_player/audio_player/librespot — здесь librespot хранит свои учётные данные и громкость.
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
        QStringLiteral("--backend"), QStringLiteral("pulseaudio"),   // в Ubuntu это PipeWire
        QStringLiteral("--bitrate"), QStringLiteral("320"),
        QStringLiteral("--cache"), cacheDir(),
        // Есть сохранённый вход — librespot использует его; нет — откроет браузер для входа.
        QStringLiteral("--enable-oauth"),
        // Не сохранять аудио на диск: кэширование контента запрещено правилами Spotify,
        // и нам оно не нужно.
        QStringLiteral("--disable-audio-cache"),
        // Не объявлять устройство в локальной сети (zeroconf): управляем им только мы.
        QStringLiteral("--disable-discovery"),
        QStringLiteral("--initial-volume"), QStringLiteral("70"),
    };

    m_outputBuffer.clear();
    m_badCredentials = false;
    m_audioKeyErrors = 0;
    setState(State::Starting,
             firstLogin ? QStringLiteral("Первый запуск: подтвердите вход librespot в браузере")
                        : QString());
    qInfo().noquote() << "librespot: запуск" << (firstLogin ? "(вход через браузер)"
                                                            : "(сохранённый вход)");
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
    m_process.terminate();                 // вежливо: SIGTERM
    if (!m_process.waitForFinished(2000))
        m_process.kill();                  // не послушался за 2 с — принудительно
    setState(State::Stopped);
}

void LibrespotProcess::onOutput()
{
    m_outputBuffer += m_process.readAll();

    // Разбираем вывод построчно; неполную последнюю строку оставляем до следующего куска.
    qsizetype newline;
    while ((newline = m_outputBuffer.indexOf('\n')) >= 0) {
        const QString line = QString::fromUtf8(m_outputBuffer.left(newline)).trimmed();
        m_outputBuffer.remove(0, newline + 1);
        if (line.isEmpty())
            continue;

        // Подробный лог librespot — только с переменной AUDIO_PLAYER_DEBUG=1,
        // ошибки и предупреждения — всегда.
        if (qEnvironmentVariableIsSet("AUDIO_PLAYER_DEBUG")
            || line.contains(QLatin1String(" ERROR ")) || line.contains(QLatin1String(" WARN "))) {
            qInfo().noquote() << "librespot:" << line;
        }

        if (line.contains(QLatin1String("error audio key"))) {
            // Spotify отказал в ключе расшифровки. Один раз бывает (сбой сети),
            // несколько подряд — значит, этому аккаунту ключи для librespot не выдают.
            if (++m_audioKeyErrors >= kMaxAudioKeyErrors) {
                setEnabledInSettings(false);
                stop();
                setState(State::Disabled,
                         QStringLiteral("Spotify не выдаёт этому аккаунту ключи расшифровки для "
                                        "librespot (известная проблема, librespot #1649). Свой звук "
                                        "выключен — играйте через телефон или официальный клиент. "
                                        "Попробовать снова: --enable-librespot"));
                qWarning().noquote() << "librespot выключен:" << m_errorString;
                return;   // процесс остановлен — дальше разбирать нечего
            }
        } else if (line.contains(QLatin1String("Unable to load key"))) {
            // То же событие, вторая строка лога — не считаем дважды.
        } else if (line.contains(QLatin1String("INVALID_CREDENTIALS"))
            || line.contains(QLatin1String("Bad credentials"))) {
            m_badCredentials = true;
        } else if (line.contains(QLatin1String("Authenticated as"))) {
            // Вход в аккаунт прошёл. Счётчик падений здесь НЕ обнуляем: после входа librespot
            // ещё подключается к Spotify Connect, и это тоже может не получиться.
            setState(State::Running);
        } else if (line.startsWith(QLatin1String("Browse to:"))) {
            qInfo().noquote() << "librespot: подтвердите вход в браузере (один раз)";
        }
    }
}

void LibrespotProcess::onFinished(int exitCode, QProcess::ExitStatus status)
{
    if (m_stopping) {
        m_stopping = false;
        return;
    }

    // Долго проработал и упал — это не «падает сразу», начинаем считать заново.
    if (m_uptime.elapsed() > kStableUptimeMs)
        m_failures = 0;
    ++m_failures;
    qWarning() << "librespot завершился: код" << exitCode
               << (status == QProcess::CrashExit ? "(упал)" : "")
               << "— попытка" << m_failures << "из" << kMaxFailures;

    // Spotify отклонил сохранённый вход — удаляем его: следующий запуск откроет браузер.
    if (m_badCredentials) {
        QFile::remove(credentialsFile());
        qInfo() << "librespot: сохранённый вход отклонён, следующий запуск попросит войти в браузере";
    }

    if (m_failures >= kMaxFailures) {
        setState(State::Failed, QStringLiteral("librespot не запускается. Запустите программу с "
                                               "AUDIO_PLAYER_DEBUG=1, чтобы увидеть его лог."));
        return;
    }

    // Пауза растёт: 2 с, 4 с, 8 с, 16 с — чтобы не долбить Spotify перезапусками.
    const int delayMs = 2000 * (1 << (m_failures - 1));
    setState(State::Starting, QStringLiteral("Перезапуск librespot через %1 с").arg(delayMs / 1000));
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
