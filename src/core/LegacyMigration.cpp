#include "LegacyMigration.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QStandardPaths>

namespace {

// Moves oldPath to newPath if the old one exists and the new one does not yet.
// QDir::rename() is a plain rename(2): instant, and the files keep their permissions.
void moveIfNeeded(const QString &oldPath, const QString &newPath)
{
    if (!QFile::exists(oldPath) || QFile::exists(newPath))
        return;
    QDir().mkpath(QFileInfo(newPath).absolutePath());
    if (QDir().rename(oldPath, newPath))
        qInfo().noquote() << "Moved" << oldPath << "→" << newPath;
    else
        qWarning().noquote() << "Could not move" << oldPath << "→" << newPath;
}

// Removes an old folder only if it is left empty (rmdir does not delete files).
void removeIfEmpty(const QString &path)
{
    QDir().rmdir(path);
}

}  // namespace

void migrateLegacyFiles()
{
    // Generic* locations do not depend on the application name, so they work before QApplication.
    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);

    moveIfNeeded(config + "/audio_player/audio_player.conf", config + "/surplay/surplay.conf");
    removeIfEmpty(config + "/audio_player");

    moveIfNeeded(cache + "/audio_player/audio_player", cache + "/surplay/surplay");
    removeIfEmpty(cache + "/audio_player");
}
