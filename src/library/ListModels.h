#pragma once

#include "spotify/Models.h"

#include <QAbstractListModel>
#include <QtQml/qqmlregistration.h>

// Модели списков для QML.
//
// Зачем не просто QVariantList (как список устройств в PlayerController): ListView в QML
// умеет работать с QAbstractListModel «по-умному» — при добавлении строк перерисовывает только
// новые, не трогая остальные, и создаёт делегаты только для видимых строк. Для плейлиста на
// 1000 треков это заметно быстрее.
//
// Как это устроено: ListView спрашивает у модели rowCount() и для каждой видимой строки —
// data(строка, роль). Роль — это имя поля, которое в делегате доступно как обычное свойство:
// roleNames() сопоставляет числу-роли имя, например NameRole → "name".

class PlaylistListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Создаётся в LibraryController")
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role { IdRole = Qt::UserRole + 1, UriRole, NameRole, ImageUrlRole, TrackCountRole, OwnerRole };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void clear();
    void append(const QList<spotify::Playlist> &items);
    const spotify::Playlist *at(int row) const;

signals:
    void countChanged();

private:
    QList<spotify::Playlist> m_items;
};

class TrackListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Создаётся в LibraryController")
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role {
        IdRole = Qt::UserRole + 1, UriRole, NameRole, ArtistsRole, AlbumRole, DurationRole, ImageUrlRole
    };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void clear();
    void append(const QList<spotify::Track> &items);
    const spotify::Track *at(int row) const;
    QStringList uris() const;

signals:
    void countChanged();

private:
    QList<spotify::Track> m_items;
};

// Универсальная «карточка» для поиска: альбом, исполнитель или плейлист.
// Модель только показывает данные; что делать по клику, решает SearchController по номеру строки.
struct Card {
    QString id;
    QString uri;
    QString name;
    QString subtitle;   // «Исполнитель · 2001», «Исполнитель», «Автор · 42 тр.»
    QUrl imageUrl;
};

class CardListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Создаётся в C++")
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role { IdRole = Qt::UserRole + 1, UriRole, NameRole, SubtitleRole, ImageUrlRole };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setItems(const QList<Card> &items);   // заменить всё содержимое разом

signals:
    void countChanged();

private:
    QList<Card> m_items;
};
