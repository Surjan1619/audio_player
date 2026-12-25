#include "CoverLoader.h"

#include <QImageReader>
#include <QNetworkAccessManager>
#include <QNetworkReply>

CoverLoader::CoverLoader(QNetworkAccessManager &network, QObject *parent)
    : QObject(parent)
    , m_network(network)
{
}

void CoverLoader::load(const QUrl &url, int sizePx)
{
    if (m_url == url)
        return;
    m_url = url;
    if (m_reply)
        m_reply->abort();   // the track changed before its cover arrived
    if (url.isEmpty()) {
        emit loaded({});
        return;
    }

    QNetworkReply *reply = m_network.get(QNetworkRequest(url));
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, url, sizePx] {
        reply->deleteLater();
        if (url != m_url)
            return;
        if (reply->error() != QNetworkReply::NoError) {
            m_url.clear();   // try again on the next state update
            emit loaded({});
            return;
        }
        // Decoding straight to the needed size: JPEG does that almost for free.
        QImageReader reader(reply);
        reader.setScaledSize({ sizePx, sizePx });
        emit loaded(reader.read());
    });
}
