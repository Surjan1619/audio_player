#include "SpotifyClientProcess.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>

#include <unistd.h>   // getuid(), to look only at our own processes

SpotifyClientProcess::SpotifyClientProcess(QObject *parent)
    : QObject(parent)
    , m_executable(QStandardPaths::findExecutable(QStringLiteral("spotify")))
{
    if (m_executable.isEmpty())
        m_state = State::NotInstalled;

    // We do not need Spotify's output (it is full of debug noise): discard it.
    m_process.setStandardOutputFile(QProcess::nullDevice());
    m_process.setStandardErrorFile(QProcess::nullDevice());

    connect(&m_process, &QProcess::finished, this, [this] {
        // The Spotify window was closed (or it crashed). Do not restart: the user may have closed it.
        qInfo() << "Spotify (official client) exited";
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
    // On Linux the official client names itself in Spotify Connect after the computer.
    return QSysInfo::machineHostName();
}

bool SpotifyClientProcess::isAlreadyRunning()
{
    // On Linux every process has a /proc/<pid>/ folder; the comm file holds the program name.
    // Look for "spotify" started by the same user (folder owner = our uid).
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
        // You started Spotify yourself: use it, but do not close it on exit.
        qInfo() << "Spotify is already running, using it";
        m_startedByUs = false;
        setState(State::Running);
        return;
    }

    qInfo() << "Starting the official Spotify in the background:" << m_executable;
    // According to Spotify's help, --minimized does nothing on Linux, but it does not hurt either; it might start working.
    m_process.start(m_executable, { QStringLiteral("--minimized") });
    if (!m_process.waitForStarted(3000)) {
        qWarning() << "Could not start Spotify:" << m_process.errorString();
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
        qInfo() << "xdotool is not installed, the Spotify window will stay open; minimize it manually"
                   " (or: sudo apt install xdotool)";
        return;
    }
    // --sync: wait until the window appears; %@: minimize all Spotify windows found.
    // Wait at most 20 seconds, then give up.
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
        return;   // not ours: leave it alone
    qInfo() << "Closing the Spotify we started";
    m_process.terminate();
    if (!m_process.waitForFinished(5000)) {
        m_process.kill();                 // did not close by itself: terminate it forcibly
        m_process.waitForFinished(2000);  // and wait, otherwise QProcess is destroyed while the process is alive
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
