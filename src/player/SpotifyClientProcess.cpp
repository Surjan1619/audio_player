#include "SpotifyClientProcess.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>

#include <unistd.h>   // getuid() — чтобы искать только свои процессы

SpotifyClientProcess::SpotifyClientProcess(QObject *parent)
    : QObject(parent)
    , m_executable(QStandardPaths::findExecutable(QStringLiteral("spotify")))
{
    if (m_executable.isEmpty())
        m_state = State::NotInstalled;

    // Вывод Spotify нам не нужен (там много отладочного шума) — выбрасываем.
    m_process.setStandardOutputFile(QProcess::nullDevice());
    m_process.setStandardErrorFile(QProcess::nullDevice());

    connect(&m_process, &QProcess::finished, this, [this] {
        // Окно Spotify закрыли (или он упал). Не перезапускаем — пользователь мог закрыть сам.
        qInfo() << "Spotify (официальный клиент) завершился";
        m_startedByUs = false;
        setState(State::Stopped);
    });
}

SpotifyClientProcess::~SpotifyClientProcess()
{
    stop();
}

QString SpotifyClientProcess::deviceName()
{
    // Официальный клиент на Linux называет себя в Spotify Connect именем компьютера.
    return QSysInfo::machineHostName();
}

bool SpotifyClientProcess::isAlreadyRunning()
{
    // В Linux у каждого процесса есть папка /proc/<pid>/, в файле comm — имя программы.
    // Ищем «spotify», запущенный тем же пользователем (владелец папки = наш uid).
    const QDir proc(QStringLiteral("/proc"));
    const auto myUid = uint(getuid());
    for (const QString &pid : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool isNumber = false;
        pid.toInt(&isNumber);
        if (!isNumber)
            continue;
        QFile comm(proc.filePath(pid + QStringLiteral("/comm")));
        if (!comm.open(QIODevice::ReadOnly))
            continue;
        if (comm.readAll().trimmed() == "spotify"
            && QFileInfo(proc.filePath(pid)).ownerId() == myUid)
            return true;
    }
    return false;
}

void SpotifyClientProcess::start()
{
    if (m_state != State::Stopped)
        return;

    if (isAlreadyRunning()) {
        // Вы запустили Spotify сами — используем его, но закрывать при выходе не будем.
        qInfo() << "Spotify уже запущен — используем его";
        m_startedByUs = false;
        setState(State::Running);
        return;
    }

    qInfo() << "Запускаем официальный Spotify в фоне:" << m_executable;
    // --minimized на Linux, по справке Spotify, не действует, но и не мешает — вдруг заработает.
    m_process.start(m_executable, { QStringLiteral("--minimized") });
    if (!m_process.waitForStarted(3000)) {
        qWarning() << "Не удалось запустить Spotify:" << m_process.errorString();
        return;
    }
    m_startedByUs = true;
    setState(State::Running);
    minimizeWindow();
}

void SpotifyClientProcess::minimizeWindow()
{
    const QString xdotool = QStandardPaths::findExecutable(QStringLiteral("xdotool"));
    if (xdotool.isEmpty()) {
        qInfo() << "xdotool не установлен — окно Spotify останется открытым, сверните его вручную"
                   " (или: sudo apt install xdotool)";
        return;
    }
    // --sync: ждать, пока окно появится; %@ — свернуть все найденные окна Spotify.
    // Ждём не дольше 20 секунд, потом прекращаем попытку.
    auto *job = new QProcess(this);
    job->start(xdotool, { QStringLiteral("search"), QStringLiteral("--sync"),
                          QStringLiteral("--onlyvisible"), QStringLiteral("--class"),
                          QStringLiteral("spotify"), QStringLiteral("windowminimize"),
                          QStringLiteral("%@") });
    connect(job, &QProcess::finished, job, &QObject::deleteLater);
    QTimer::singleShot(20000, job, [job] {
        if (job->state() != QProcess::NotRunning)
            job->kill();
    });
}

void SpotifyClientProcess::stop()
{
    if (!m_startedByUs || m_process.state() == QProcess::NotRunning)
        return;   // не наш — не трогаем
    qInfo() << "Закрываем Spotify, который запускали мы";
    m_process.terminate();
    if (!m_process.waitForFinished(5000)) {
        m_process.kill();                 // не закрылся сам — завершаем принудительно
        m_process.waitForFinished(2000);  // и дожидаемся, иначе QProcess удалится при живом процессе
    }
    m_startedByUs = false;
    setState(State::Stopped);
}

void SpotifyClientProcess::setState(State state)
{
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged();
}
