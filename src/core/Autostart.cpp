#include "Autostart.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>

namespace {
QString filePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
           + QStringLiteral("/autostart/surplay.desktop");
}
}

bool autostart::isEnabled() { return QFile::exists(filePath()); }

bool autostart::setEnabled(bool enabled)
{
    QFile file(filePath());
    if (!enabled)
        return !file.exists() || file.remove();
    QDir().mkpath(QFileInfo(file).path());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    const QString text = QStringLiteral("[Desktop Entry]\nType=Application\nName=Surplay\n"
                                        "Comment=Floating Spotify island\nExec=\"%1\"\nTerminal=false\n")
                             .arg(QCoreApplication::applicationFilePath());
    return file.write(text.toUtf8()) > 0;
}
