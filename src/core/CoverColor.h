#pragma once

#include <QColor>
#include <QHash>
#include <QObject>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

class QImage;
class QNetworkAccessManager;

// «Главный цвет» обложки — для фона шапки плейлиста, карточки «Сейчас играет»
// и свечения панели вверху. В QML:
//
//     CoverColor { id: mood; source: player.coverUrl }
//     … color: mood.ready ? mood.color : Theme.accent
//
// Картинка скачивается (через тот же дисковый кэш, что и обложки), уменьшается до 48×48,
// и по пикселям выбирается самый «заметный» оттенок. Результат запоминается по адресу,
// поэтому повторно обложка не считается.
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

    // Сам алгоритм — отдельно и без сети, чтобы его можно было проверить тестом.
    // Возвращает цвет, пригодный для тёмного интерфейса (не слишком тёмный и не белый).
    static QColor dominantColor(const QImage &image);

signals:
    void sourceChanged();
    void colorChanged();

private:
    void setColor(const QColor &color);

    QUrl m_source;
    QColor m_color;
};

// Общая для всех CoverColor часть: сеть и кэш готовых цветов. Создаётся при первом
// обращении и живёт, пока живёт приложение (родитель — QCoreApplication).
class CoverColorService : public QObject
{
    Q_OBJECT

public:
    static CoverColorService *instance();

    // Цвет уже посчитан? Тогда сразу вернём; иначе начнём считать и пришлём colorReady.
    QColor cached(const QUrl &url) const { return m_cache.value(url); }
    void request(const QUrl &url);

signals:
    void colorReady(const QUrl &url, const QColor &color);

private:
    explicit CoverColorService(QObject *parent);

    QNetworkAccessManager *m_network;
    QHash<QUrl, QColor> m_cache;
    QHash<QUrl, bool> m_pending;   // уже скачивается — второй раз не просим
};
