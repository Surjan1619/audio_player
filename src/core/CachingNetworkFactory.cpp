#include "CachingNetworkFactory.h"

#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QStandardPaths>

QNetworkAccessManager *CachingNetworkFactory::create(QObject *parent)
{
    auto *manager = new QNetworkAccessManager(parent);
    auto *cache = new QNetworkDiskCache(manager);   // the cache is deleted together with the manager
    cache->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                             + QStringLiteral("/covers"));
    cache->setMaximumCacheSize(200LL * 1024 * 1024);   // 200 MB
    manager->setCache(cache);
    return manager;
}
