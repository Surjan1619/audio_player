#pragma once

#include <QQmlNetworkAccessManagerFactory>

// Сетевой «завод» для QML: все картинки, которые грузит Image { source: "https://…" },
// идут через QNetworkAccessManager с дисковым кэшем (QNetworkDiskCache).
// Обложки сохраняются в ~/.cache/audio_player/audio_player/covers и при следующем показе берутся с диска —
// без повторной загрузки из интернета. Размер кэша ограничен, старые файлы удаляются сами.
//
// create() движок QML может вызвать из разных потоков (картинки грузятся в фоне),
// поэтому здесь нет общего состояния — каждый вызов создаёт свой менеджер.
class CachingNetworkFactory : public QQmlNetworkAccessManagerFactory
{
public:
    QNetworkAccessManager *create(QObject *parent) override;
};
