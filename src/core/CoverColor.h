#pragma once

#include <QColor>
#include <QHash>
#include <QObject>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

class QImage;
class QNetworkAccessManager;

// The "main colour" of a cover, used for the playlist header background, the "Now playing" card
// and the glow of the top bar. In QML:
//
//     CoverColor { id: mood; source: player.coverUrl }
//     … color: mood.ready ? mood.color : Theme.accent
//
// The image is downloaded (through the same disk cache as the covers), scaled down to 48×48,
// and the most "noticeable" hue is picked from its pixels. The result is remembered per URL,
// so a cover is never processed twice.
class CoverColor : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QColor color READ color NOTIFY colorChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY colorChanged)

public:
    explicit CoverColor(QObject *parent = nullptr);

    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    QColor color() const { return m_color; }
    bool ready() const { return m_color.isValid(); }

    // The algorithm itself lives separately and without networking, so it can be unit-tested.
    // Returns a colour that suits a dark UI (not too dark and not white).
    static QColor dominantColor(const QImage &image);

signals:
    void sourceChanged();
    void colorChanged();

private:
    void setColor(const QColor &color);

    QUrl m_source;
    QColor m_color;
};

// The part shared by all CoverColor items: networking and the cache of computed colours.
// Created on first use and lives as long as the application (its parent is QCoreApplication).
class CoverColorService : public QObject
{
    Q_OBJECT

public:
    static CoverColorService *instance();

    // Colour already computed? Return it right away; otherwise start computing and emit colorReady.
    QColor cached(const QUrl &url) const { return m_cache.value(url); }
    void request(const QUrl &url);

signals:
    void colorReady(const QUrl &url, const QColor &color);

private:
    explicit CoverColorService(QObject *parent);

    QNetworkAccessManager *m_network;
    QHash<QUrl, QColor> m_cache;
    QHash<QUrl, bool> m_pending;   // already downloading: don't request it twice
};
