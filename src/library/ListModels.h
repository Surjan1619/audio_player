#pragma once

#include "spotify/Models.h"

#include <QAbstractListModel>
#include <QtQml/qqmlregistration.h>

// List models for QML.
//
// Why not just a QVariantList (like the device list in PlayerController): QML ListView
// works with a QAbstractListModel "smartly": when rows are added it redraws only the
// new ones without touching the rest, and creates delegates only for visible rows. For a playlist of
// 1000 tracks this is noticeably faster.
//
// How it works: ListView asks the model for rowCount() and, for each visible row,
// data(row, role). A role is a field name available in the delegate as an ordinary property:
// roleNames() maps a role number to a name, e.g. NameRole → "name".

class PlaylistListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in LibraryController")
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
    QML_UNCREATABLE("Created in LibraryController")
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

// A generic "card" for search: an album, an artist or a playlist.
// The model only shows data; what a click does is decided by SearchController by row number.
struct Card {
    QString id;
    QString uri;
    QString name;
    QString subtitle;   // "Artist · 2001", "Artist", "Owner · 42 tracks"
    QUrl imageUrl;
};

class CardListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in C++")
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role { IdRole = Qt::UserRole + 1, UriRole, NameRole, SubtitleRole, ImageUrlRole };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setItems(const QList<Card> &items);   // replace all contents at once

signals:
    void countChanged();

private:
    QList<Card> m_items;
};
