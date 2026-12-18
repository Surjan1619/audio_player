#pragma once

#include <QQmlNetworkAccessManagerFactory>

// Network "factory" for QML: every picture loaded by Image { source: "https://…" }
// goes through a QNetworkAccessManager with a disk cache (QNetworkDiskCache).
// Covers are stored in ~/.cache/audio_player/audio_player/covers and next time they are read from disk,
// without downloading them again. The cache size is limited; old files are removed automatically.
//
// The QML engine may call create() from different threads (images load in the background),
// so there is no shared state here: every call creates its own manager.
class CachingNetworkFactory : public QQmlNetworkAccessManagerFactory
{
public:
    QNetworkAccessManager *create(QObject *parent) override;
};
