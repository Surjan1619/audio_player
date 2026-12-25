#pragma once

#include <QImage>
#include <QObject>
#include <QPointer>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

// Downloads the cover of the current track. Only one cover is ever needed, so there is no cache:
// the image is decoded straight to the size it is shown at, and the previous one is forgotten.
class CoverLoader : public QObject
{
    Q_OBJECT

public:
    explicit CoverLoader(QNetworkAccessManager &network, QObject *parent = nullptr);

    // Starts loading. An empty URL (nothing is playing) reports a null image right away.
    void load(const QUrl &url, int sizePx);

signals:
    void loaded(const QImage &cover);

private:
    QNetworkAccessManager &m_network;
    QPointer<QNetworkReply> m_reply;
    QUrl m_url;
};
